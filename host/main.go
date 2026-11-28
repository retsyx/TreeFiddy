// treefiddy-update updates the firmware of a Tree Fiddy mouse (Logitech M240) over Bluetooth.
//
// Normal update: the mouse is paired with this computer and connected. The tool reads the mouse's
// version through its update service, tells it to restart into the updater (a separate image that
// MCUboot starts), uploads the new image to the updater over SMP and restarts the mouse, which keeps
// its pairing. Recovery (-recover): the mouse is already in update mode (bottom button held while
// the battery goes in, or no working firmware), so the tool talks to the updater directly.
// Settings (-config): lists and changes the mouse's runtime settings through its settings service.
package main

import (
	"flag"
	"fmt"
	"os"
	"strconv"
	"time"

	"tinygo.org/x/bluetooth"
)

const usageText = `Usage: treefiddy-update [options] firmware.bin
       treefiddy-update -info
       treefiddy-update -config [name=value ...] [defaults]

Updates a Tree Fiddy mouse over Bluetooth. firmware.bin comes from scripts/build.sh --release
(firmware/m240/build/treefiddy-<version>.bin). The mouse must be paired with this computer and
connected (click or move it first). It keeps working until the upload starts, then restarts with
the new firmware; the pairing is kept.

-config lists the mouse's settings. name=value arguments change settings first (for example
invert_x=on sensitivity=133); "defaults" restores the firmware's defaults. The mouse saves changes
at once and keeps them across restarts and firmware updates.

If the mouse has no working firmware: hold its bottom button while inserting the battery (keep
holding for 1 s; the LED double-blinks), then run with -recover.

Options:
`

func fail(format string, args ...any) {
	fmt.Fprintf(os.Stderr, "error: "+format+"\n", args...)
	os.Exit(1)
}

func main() {
	info := flag.Bool("info", false, "show the mouse's firmware version and exit")
	recoverMode := flag.Bool("recover", false, "the mouse is already in update mode: upload to its updater directly")
	id := flag.String("id", "", "updater ID (XXXX in \"Tree Fiddy Update XXXX\") when several mice are in update mode")
	address := flag.String("address", "", "Bluetooth address of the paired mouse, if it is not found automatically (Linux, Windows)")
	force := flag.Bool("force", false, "upload an image that is not built for the mouse firmware slot")
	config := flag.Bool("config", false, "show the mouse's settings; name=value arguments or \"defaults\" change them first")
	flag.Usage = func() {
		fmt.Fprint(os.Stderr, usageText)
		flag.PrintDefaults()
	}
	flag.Parse()
	if *config && (*info || *recoverMode) {
		fail("-config cannot be combined with -info or -recover")
	}

	var img *firmwareImage
	if !*info && !*config {
		if flag.NArg() != 1 {
			flag.Usage()
			os.Exit(2)
		}
		var err error
		if img, err = loadImage(flag.Arg(0), *force); err != nil {
			fail("%v", err)
		}
		fmt.Printf("Firmware file: version %s, %d bytes\n", img.version, len(img.data))
	}

	adapter := bluetooth.DefaultAdapter
	if err := adapter.Enable(); err != nil {
		fail("Bluetooth: %v", err)
	}

	if *config {
		dev, err := findPairedMouse(adapter, *address, configServiceUUID)
		if err != nil {
			if old, err := findPairedMouse(adapter, *address, updateServiceUUID); err == nil {
				releasePairedMouse(old)
				fail("the mouse's firmware has no settings service: update it first")
			}
			fail("%v\nIs the mouse paired with this computer and awake (click it)?", err)
		}
		err = configure(dev, flag.Args())
		releasePairedMouse(dev)
		if err != nil {
			fail("%v", err)
		}
		return
	}

	// 1. Find the updater's name: from the running mouse, or (recovery) from -id / any updater
	name := ""
	if *recoverMode {
		if *id != "" {
			n, err := strconv.ParseUint(*id, 16, 16)
			if err != nil {
				fail("-id: expected 4 hex digits")
			}
			name = updaterName(uint16(n))
		}
	} else {
		dev, err := findPairedMouse(adapter, *address, updateServiceUUID)
		if err != nil {
			fail("%v\nIs the mouse paired with this computer and awake (click it)? A mouse in update mode needs -recover.", err)
		}
		mi, err := readMouseInfo(dev)
		if err != nil {
			releasePairedMouse(dev)
			fail("%v", err)
		}
		fmt.Printf("Mouse: Tree Fiddy %s (updater ID %04X)\n", mi.version, mi.updaterID)
		if *info {
			releasePairedMouse(dev)
			return
		}
		name = updaterName(mi.updaterID)
		fmt.Println("Restarting the mouse into its updater...")
		if _, err := mi.control.Write([]byte{cmdEnterUpdater}); err != nil {
			releasePairedMouse(dev)
			fail("sending the update command: %v", err)
		}
		releasePairedMouse(dev)
	}
	if *info {
		fail("-info cannot be combined with -recover")
	}

	// 2. Connect to the updater and upload. A lost connection is retried: the updater resumes an
	//    interrupted upload of the same image where it stopped.
	what := name
	if what == "" {
		what = "a mouse in update mode"
	}
	fmt.Printf("Looking for %s...\n", what)
	const attempts = 5
	start := time.Now()
	for attempt := 1; ; attempt++ {
		r, err := findUpdater(adapter, name, 30*time.Second)
		if err != nil {
			fail("%v", err)
		}
		name = r.LocalName() // stay with this mouse for any retry
		upd, smp, err := connectUpdater(adapter, r)
		if err == nil {
			smp.queryBufSize()
			if attempt == 1 {
				fmt.Printf("Connected to %s. Uploading (the first step erases the old firmware)...\n", name)
			}
			err = smp.upload(img, func(done, total int) {
				fmt.Printf("\r  %3d%%  %d / %d bytes", done*100/total, done, total)
			})
			fmt.Println()
			if err == nil {
				fmt.Printf("Uploaded in %.0f s. Restarting the mouse...\n", time.Since(start).Seconds())
				smp.reset()
				_ = upd.Disconnect()
				break
			}
			_ = upd.Disconnect()
		}
		if attempt == attempts {
			fail("upload failed: %v\nThe mouse stays in update mode; run again with -recover.", err)
		}
		fmt.Printf("  connection lost (%v), reconnecting...\n", err)
		time.Sleep(2 * time.Second)
	}

	// 3. Wait for the mouse to come back (paired computers reconnect on their own)
	if !*recoverMode {
		for t := time.Now(); time.Since(t) < 30*time.Second; time.Sleep(2 * time.Second) {
			dev, err := findPairedMouse(adapter, *address, updateServiceUUID)
			if err != nil {
				continue
			}
			mi, err := readMouseInfo(dev)
			releasePairedMouse(dev)
			if err == nil {
				fmt.Printf("Done: the mouse runs Tree Fiddy %s.\n", mi.version)
				return
			}
		}
	}
	fmt.Println("Done. The mouse restarts with the new firmware; if it does not reconnect, click it.")
}
