// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"errors"
	"time"

	"tinygo.org/x/bluetooth"
)

// findPairedMouse connects to the mouse the computer is already connected to, recognised by service.
// BlueZ lists connected devices, with the services it discovered, at the start of a scan. Never call
// Disconnect on the result: BlueZ would drop the computer's own connection to the mouse.
func findPairedMouse(a *bluetooth.Adapter, address string, service bluetooth.UUID) (bluetooth.Device, error) {
	var addr bluetooth.Address
	if address != "" {
		mac, err := bluetooth.ParseMAC(address)
		if err != nil {
			return bluetooth.Device{}, err
		}
		addr = bluetooth.Address{MACAddress: bluetooth.NewMACAddress(mac, true)}
	} else {
		found := false
		err := scan(a, 3*time.Second, func(r bluetooth.ScanResult) bool {
			if r.HasServiceUUID(service) {
				addr, found = r.Address, true
			}
			return found
		})
		if err != nil {
			return bluetooth.Device{}, err
		}
		if !found {
			return bluetooth.Device{}, errors.New("no connected Tree Fiddy mouse found")
		}
	}
	return a.Connect(addr, bluetooth.ConnectionParams{})
}

// maxWriteLen: BlueZ reports the ATT MTU
func maxWriteLen(c bluetooth.DeviceCharacteristic) int {
	mtu, err := c.GetMTU()
	if err != nil || mtu < 23 {
		return 20
	}
	return int(mtu) - 3
}

// releasePairedMouse leaves the computer's connection to the mouse alone (see findPairedMouse).
func releasePairedMouse(dev bluetooth.Device) {}
