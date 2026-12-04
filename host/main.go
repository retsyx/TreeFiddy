// SPDX-License-Identifier: GPL-3.0-only

// treefiddy-config configures a Tree Fiddy mouse (Logitech M240) over Bluetooth: its settings, its
// firmware version and its firmware.
//
// Settings (-list, -get, -set) go through the settings service of the paired, connected mouse, the
// version (-info) through its update service (release builds). A password (-set-password,
// -remove-password; none by default) gates every change: -set, -update and the password itself. Update (-update): the tool tells the
// mouse to restart into the updater (a separate image that MCUboot starts), uploads the new image to
// the updater over SMP and restarts the mouse, which keeps its pairing. Recovery (-recover): the
// mouse is already in update mode (bottom button held while the battery goes in, or no working
// firmware), so the tool talks to the updater directly.
package main

import (
	"errors"
	"flag"
	"fmt"
	"os"
	"strconv"
	"time"

	"tinygo.org/x/bluetooth"
)

const usageText = `Usage: treefiddy-config -list | -get [name ...] | -set name=value ... | -info
       treefiddy-config -update firmware.bin | -recover firmware.bin
       treefiddy-config -set-password | -remove-password

Configures a Tree Fiddy mouse over Bluetooth. The mouse must be paired with this computer and
connected (click or move it first). Changed settings are saved on the mouse at once and kept across
restarts and firmware updates. firmware.bin comes from scripts/build.sh --release
(firmware/m240/build/treefiddy-<version>.bin); the mouse keeps working until the upload starts,
then restarts with the new firmware and keeps its pairing.

With a password set on the mouse, -set, -update and the password options ask for it. Passwords are
read from the terminal, or one per line from standard input when it is not a terminal.

If the mouse has no working firmware: hold its bottom button while inserting the battery (keep
holding for 1 s; the LED double-blinks), then use -recover.

Options:
`

func fail(format string, args ...any) {
	fmt.Fprintf(os.Stderr, "error: "+format+"\n", args...)
	os.Exit(1)
}

func usageError(format string, args ...any) {
	fmt.Fprintf(os.Stderr, "error: "+format+"\n\n", args...)
	flag.Usage()
	os.Exit(2)
}

func main() {
	list := flag.Bool("list", false, "show the settings with their values, defaults, ranges and descriptions")
	get := flag.Bool("get", false, "print the named settings, or all of them, as name=value lines")
	set := flag.Bool("set", false, "change settings given as name=value; \"defaults\" restores the firmware's defaults")
	info := flag.Bool("info", false, "show the firmware version")
	setPw := flag.Bool("set-password", false, "set the mouse's password, or change it")
	removePw := flag.Bool("remove-password", false, "remove the mouse's password")
	update := flag.Bool("update", false, "install firmware.bin on the paired mouse")
	recoverMode := flag.Bool("recover", false, "install firmware.bin on a mouse that is already in update mode")
	id := flag.String("id", "", "with -recover: updater ID (XXXX in \"Tree Fiddy Update XXXX\") when several mice are in update mode")
	address := flag.String("address", "", "Bluetooth address of the paired mouse, if it is not found automatically (Linux, Windows)")
	force := flag.Bool("force", false, "with -update or -recover: install an image that is not built for the mouse firmware slot")
	flag.Usage = func() {
		fmt.Fprint(os.Stderr, usageText)
		flag.PrintDefaults()
	}
	flag.Parse()

	modes := 0
	for _, m := range []bool{*list, *get, *set, *info, *update, *recoverMode, *setPw, *removePw} {
		if m {
			modes++
		}
	}
	args := flag.Args()
	switch {
	case modes != 1:
		usageError("use one of -list, -get, -set, -info, -update, -recover, -set-password, -remove-password")
	case (*list || *info || *setPw || *removePw) && len(args) > 0:
		usageError("unexpected arguments: %v", args)
	case *set && len(args) == 0:
		usageError("-set needs name=value arguments or defaults")
	case (*update || *recoverMode) && len(args) != 1:
		usageError("expected one firmware file")
	}

	var img *firmwareImage
	if *update || *recoverMode {
		var err error
		if img, err = loadImage(args[0], *force); err != nil {
			fail("%v", err)
		}
		fmt.Printf("Firmware file: version %s, %d bytes\n", img.version, len(img.data))
	}

	adapter := bluetooth.DefaultAdapter
	if err := adapter.Enable(); err != nil {
		fail("Bluetooth: %v", err)
	}

	switch {
	case *list || *get || *set || *setPw || *removePw:
		dev := pairedMouse(adapter, *address, configServiceUUID)
		var err error
		switch {
		case *list:
			err = listSettings(dev)
		case *get:
			err = getSettings(dev, args)
		case *set:
			err = setSettings(dev, args)
		case *setPw:
			err = setPassword(dev)
		default:
			err = removePassword(dev)
		}
		releasePairedMouse(dev)
		if err != nil {
			fail("%v", err)
		}
	case *info:
		dev := pairedMouse(adapter, *address, updateServiceUUID)
		mi, err := readMouseInfo(dev)
		releasePairedMouse(dev)
		if err != nil {
			fail("%v", err)
		}
		fmt.Printf("Mouse: Tree Fiddy %s (updater ID %04X)\n", mi.version, mi.updaterID)
	default:
		updateFirmware(adapter, img, *recoverMode, *id, *address)
	}
}

// pairedMouse finds the paired, connected mouse by one of its services, or exits with the reason.
func pairedMouse(a *bluetooth.Adapter, address string, service bluetooth.UUID) bluetooth.Device {
	dev, err := findPairedMouse(a, address, service)
	if err == nil {
		return dev
	}
	// A mouse with only the other service tells why this one is missing
	other, why := updateServiceUUID, "its firmware has no settings service yet: update it first (-update)"
	if service == updateServiceUUID {
		other, why = configServiceUUID, "it runs a debug build, which has no update service (flash a release build over SWD)"
	}
	if d, err := findPairedMouse(a, address, other); err == nil {
		releasePairedMouse(d)
		fail("the mouse is connected, but %s", why)
	}
	fail("%v\nIs the mouse paired with this computer and awake (click it)? A mouse in update mode needs -recover.", err)
	return bluetooth.Device{}
}

// updateFirmware installs img on the paired mouse or, with recoverMode, on a mouse in update mode.
func updateFirmware(adapter *bluetooth.Adapter, img *firmwareImage, recoverMode bool, id, address string) {
	// 1. Find the updater's name: from the running mouse, or (recovery) from -id / any updater
	name := ""
	if recoverMode {
		if id != "" {
			n, err := strconv.ParseUint(id, 16, 16)
			if err != nil {
				fail("-id: expected 4 hex digits")
			}
			name = updaterName(uint16(n))
		}
	} else {
		dev := pairedMouse(adapter, address, updateServiceUUID)
		mi, err := readMouseInfo(dev)
		if err != nil {
			releasePairedMouse(dev)
			fail("%v", err)
		}
		fmt.Printf("Mouse: Tree Fiddy %s (updater ID %04X)\n", mi.version, mi.updaterID)
		name = updaterName(mi.updaterID)
		key, err := unlock(dev)
		if err != nil {
			releasePairedMouse(dev)
			fail("%v", err)
		}
		fmt.Println("Restarting the mouse into its updater...")
		if _, err := mi.control.Write(append([]byte{cmdEnterUpdater}, key...)); err != nil {
			releasePairedMouse(dev)
			fail("sending the update command: %v", err)
		}
		releasePairedMouse(dev)
	}

	// 2. Connect to the updater and upload. A lost connection is retried: the updater resumes an
	//    interrupted upload of the same image where it stopped. An error the updater reports is not.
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
				fmt.Printf("Connected to %s. Uploading...\n", name)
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
			var ue *updaterError
			if errors.As(err, &ue) {
				fail("upload failed: %v\nThe mouse stays in update mode: install a working image with -recover.", err)
			}
		}
		if attempt == attempts {
			fail("upload failed: %v\nThe mouse stays in update mode; run again with -recover.", err)
		}
		fmt.Printf("  %v - reconnecting...\n", err)
		time.Sleep(2 * time.Second)
	}

	// 3. Wait for the mouse to come back (paired computers reconnect on their own)
	if !recoverMode {
		for t := time.Now(); time.Since(t) < 30*time.Second; time.Sleep(2 * time.Second) {
			dev, err := findPairedMouse(adapter, address, updateServiceUUID)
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
