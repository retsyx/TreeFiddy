// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"errors"
	"strconv"
	"strings"

	"golang.org/x/sys/windows"
	"tinygo.org/x/bluetooth"
)

// findPairedMouse connects to a paired Tree Fiddy mouse. Windows creates a device node for every GATT
// service of a paired device, "BTHLEDEVICE\{<service UUID>}_..._<address>\..."; the node of the
// given service gives the mouse's address.
func findPairedMouse(a *bluetooth.Adapter, address string, service bluetooth.UUID) (bluetooth.Device, error) {
	var mac bluetooth.MAC
	var err error
	if address != "" {
		mac, err = bluetooth.ParseMAC(address)
	} else {
		mac, err = pairedMouseAddress(service)
	}
	if err != nil {
		return bluetooth.Device{}, err
	}
	return a.Connect(bluetooth.Address{MACAddress: bluetooth.NewMACAddress(mac, true)}, bluetooth.ConnectionParams{})
}

func pairedMouseAddress(service bluetooth.UUID) (bluetooth.MAC, error) {
	want := "{" + strings.ToUpper(service.String()) + "}"
	// Connected (present) devices first, then any paired one
	for _, flags := range []windows.DIGCF{windows.DIGCF_ALLCLASSES | windows.DIGCF_PRESENT, windows.DIGCF_ALLCLASSES} {
		devs, err := windows.SetupDiGetClassDevsEx(nil, "BTHLEDEVICE", 0, flags, 0, "")
		if err != nil {
			continue
		}
		for i := 0; ; i++ {
			info, err := devs.EnumDeviceInfo(i)
			if errors.Is(err, windows.ERROR_NO_MORE_ITEMS) {
				break
			}
			if err != nil {
				continue
			}
			id, err := devs.DeviceInstanceID(info)
			if err != nil {
				continue
			}
			id = strings.ToUpper(id)
			parts := strings.Split(id, `\`)
			if len(parts) < 2 || !strings.Contains(parts[1], want) {
				continue
			}
			hex := parts[1][strings.LastIndex(parts[1], "_")+1:]
			v, err := strconv.ParseUint(hex, 16, 64)
			if err != nil || len(hex) != 12 {
				continue
			}
			var mac bluetooth.MAC
			for b := range mac {
				mac[b] = byte(v >> (8 * b))
			}
			devs.Close()
			return mac, nil
		}
		devs.Close()
	}
	return bluetooth.MAC{}, errors.New("no paired Tree Fiddy mouse found")
}

// maxWriteLen: Windows reports the ATT MTU (GattSession.MaxPduSize)
func maxWriteLen(c bluetooth.DeviceCharacteristic) int {
	mtu, err := c.GetMTU()
	if err != nil || mtu < 23 {
		return 20
	}
	return int(mtu) - 3
}

// releasePairedMouse closes this program's GATT session; Windows keeps its own connection.
func releasePairedMouse(dev bluetooth.Device) { _ = dev.Disconnect() }
