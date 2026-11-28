// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"sort"
	"strings"
	"time"

	"tinygo.org/x/bluetooth"
)

var (
	// The mouse firmware's update service (firmware/m240/src/update.c)
	updateServiceUUID = mustUUID("aacb0001-7758-4ab2-a227-5f29afbf6455")
	updateInfoUUID    = mustUUID("aacb0002-7758-4ab2-a227-5f29afbf6455")
	updateControlUUID = mustUUID("aacb0003-7758-4ab2-a227-5f29afbf6455")

	// MCUmgr SMP service of the updater (firmware/updater)
	smpServiceUUID = mustUUID("8d53dc1d-1db7-4cd3-868b-8a527460aa84")
	smpCharUUID    = mustUUID("da2e7828-fbce-4e01-ae9e-261174997c48")
)

// The updater advertises as "Tree Fiddy Update XXXX", XXXX = the ID from the mouse's info
const updaterNamePrefix = "Tree Fiddy Update"

const cmdEnterUpdater = 0x01

func mustUUID(s string) bluetooth.UUID {
	u, err := bluetooth.ParseUUID(s)
	if err != nil {
		panic(err)
	}
	return u
}

// scan runs a scan until match returns true or timeout passes. Stopping is safe against the next scan.
// TFC_DEBUG=1 in the environment prints every scan result.
func scan(a *bluetooth.Adapter, timeout time.Duration, match func(bluetooth.ScanResult) bool) error {
	done := make(chan struct{})
	go func() {
		select {
		case <-time.After(timeout):
			_ = a.StopScan()
		case <-done:
		}
	}()
	debug := os.Getenv("TFC_DEBUG") != ""
	err := a.Scan(func(a *bluetooth.Adapter, r bluetooth.ScanResult) {
		if debug {
			fmt.Fprintf(os.Stderr, "scan: %s %q rssi %d\n", r.Address.String(), r.LocalName(), r.RSSI)
		}
		if match(r) {
			_ = a.StopScan()
		}
	})
	close(done)
	return err
}

type mouseInfo struct {
	version   string
	updaterID uint16
	control   bluetooth.DeviceCharacteristic
}

// readMouseInfo reads the update service of a connected Tree Fiddy mouse.
func readMouseInfo(dev bluetooth.Device) (*mouseInfo, error) {
	svcs, err := dev.DiscoverServices([]bluetooth.UUID{updateServiceUUID})
	if err != nil || len(svcs) == 0 {
		return nil, errors.New("the device has no Tree Fiddy update service (a debug build, or not a Tree Fiddy mouse)")
	}
	chars, err := svcs[0].DiscoverCharacteristics([]bluetooth.UUID{updateInfoUUID, updateControlUUID})
	if err != nil {
		return nil, err
	}
	info := &mouseInfo{}
	var infoChar *bluetooth.DeviceCharacteristic
	for i := range chars {
		switch chars[i].UUID() {
		case updateInfoUUID:
			infoChar = &chars[i]
		case updateControlUUID:
			info.control = chars[i]
		}
	}
	if infoChar == nil {
		return nil, errors.New("update service without info characteristic")
	}
	buf := make([]byte, 32)
	n, err := infoChar.Read(buf)
	if err != nil {
		return nil, fmt.Errorf("reading the mouse's firmware info: %w", err)
	}
	if n < 6 || buf[0] != 1 {
		return nil, fmt.Errorf("unknown firmware info format %x", buf[:n])
	}
	info.version = fmt.Sprintf("%d.%d.%d", buf[1], buf[2], buf[3])
	info.updaterID = binary.LittleEndian.Uint16(buf[4:])
	return info, nil
}

func updaterName(id uint16) string { return fmt.Sprintf("%s %04X", updaterNamePrefix, id) }

// findUpdater scans for the updater: by exact name when the ID is known, otherwise for any updater
// (it must then be the only one in range).
func findUpdater(a *bluetooth.Adapter, name string, timeout time.Duration) (bluetooth.ScanResult, error) {
	seen := map[string]bluetooth.ScanResult{}
	collect := func(r bluetooth.ScanResult) {
		n := r.LocalName()
		if (name != "" && n == name) || (name == "" && strings.HasPrefix(n, updaterNamePrefix)) {
			seen[n] = r
		}
	}
	err := scan(a, timeout, func(r bluetooth.ScanResult) bool {
		collect(r)
		return len(seen) > 0
	})
	if err == nil && name == "" && len(seen) > 0 {
		// Any updater: listen 3 s more for others, in a new scan (macOS reports each device only
		// once per scan)
		err = scan(a, 3*time.Second, func(r bluetooth.ScanResult) bool {
			collect(r)
			return false
		})
	}
	if err != nil {
		return bluetooth.ScanResult{}, fmt.Errorf("scanning: %w", err)
	}
	switch len(seen) {
	case 0:
		if name != "" {
			return bluetooth.ScanResult{}, fmt.Errorf("%q not found", name)
		}
		return bluetooth.ScanResult{}, errors.New("no mouse in update mode found")
	case 1:
		for _, r := range seen {
			return r, nil
		}
	}
	names := make([]string, 0, len(seen))
	for n := range seen {
		names = append(names, n)
	}
	sort.Strings(names)
	return bluetooth.ScanResult{}, fmt.Errorf("several mice in update mode (%s): choose one with -id XXXX", strings.Join(names, ", "))
}

// connectUpdater connects to the updater and opens its SMP characteristic. On error nothing stays
// connected.
func connectUpdater(a *bluetooth.Adapter, r bluetooth.ScanResult) (bluetooth.Device, *smpClient, error) {
	dev, err := a.Connect(r.Address, bluetooth.ConnectionParams{ConnectionTimeout: bluetooth.NewDuration(10 * time.Second)})
	if err != nil {
		return bluetooth.Device{}, nil, fmt.Errorf("connecting to %s: %w", r.LocalName(), err)
	}
	fail := func(err error) (bluetooth.Device, *smpClient, error) {
		_ = dev.Disconnect()
		return bluetooth.Device{}, nil, err
	}
	svcs, err := dev.DiscoverServices([]bluetooth.UUID{smpServiceUUID})
	if err != nil || len(svcs) == 0 {
		return fail(fmt.Errorf("%s has no SMP service", r.LocalName()))
	}
	chars, err := svcs[0].DiscoverCharacteristics([]bluetooth.UUID{smpCharUUID})
	if err != nil || len(chars) == 0 {
		return fail(fmt.Errorf("%s has no SMP characteristic", r.LocalName()))
	}
	smp, err := newSMP(chars[0])
	if err != nil {
		return fail(err)
	}
	return dev, smp, nil
}
