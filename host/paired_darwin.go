// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"errors"
	"sync"
	"time"

	"github.com/tinygo-org/cbgo"
	"tinygo.org/x/bluetooth"
)

type stateDelegate struct {
	cbgo.CentralManagerDelegateBase
	poweredOn chan struct{}
}

func (d *stateDelegate) CentralManagerDidUpdateState(cm cbgo.CentralManager) {
	if cm.State() == cbgo.ManagerStatePoweredOn {
		select {
		case d.poweredOn <- struct{}{}:
		default:
		}
	}
}

// The central manager findPairedMouse asks for system-connected peripherals, created once
var system struct {
	once  sync.Once
	cm    cbgo.CentralManager
	state stateDelegate
}

func systemCentral() (cbgo.CentralManager, error) {
	system.once.Do(func() {
		system.state.poweredOn = make(chan struct{}, 1)
		system.cm = cbgo.NewCentralManager(nil)
		system.cm.SetDelegate(&system.state)
	})
	if system.cm.State() != cbgo.ManagerStatePoweredOn {
		select {
		case <-system.state.poweredOn:
		case <-time.After(10 * time.Second):
			return system.cm, errors.New("Bluetooth is not available")
		}
	}
	return system.cm, nil
}

// findPairedMouse connects to the mouse the Mac is already connected to: CoreBluetooth hands out
// system-connected peripherals by service (retrieveConnectedPeripheralsWithServices). macOS hides
// addresses, so the address option is not used here.
func findPairedMouse(a *bluetooth.Adapter, address string, service bluetooth.UUID) (bluetooth.Device, error) {
	cm, err := systemCentral()
	if err != nil {
		return bluetooth.Device{}, err
	}
	// The wanted service first; if macOS did not list it, any connected device with a Battery
	// Service is a candidate, checked by connecting.
	var candidates []cbgo.Peripheral
	for _, s := range []string{service.String(), "180F"} {
		u, err := cbgo.ParseUUID(s)
		if err != nil {
			continue
		}
		candidates = cm.RetrieveConnectedPeripheralsWithServices([]cbgo.UUID{u})
		if len(candidates) > 0 {
			break
		}
	}
	for _, p := range candidates {
		id, err := bluetooth.ParseUUID(p.Identifier().String())
		if err != nil {
			continue
		}
		dev, err := a.Connect(bluetooth.Address{UUID: id}, bluetooth.ConnectionParams{})
		if err != nil {
			continue
		}
		if svcs, err := dev.DiscoverServices([]bluetooth.UUID{service}); err == nil && len(svcs) > 0 {
			return dev, nil
		}
		_ = dev.Disconnect()
	}
	return bluetooth.Device{}, errors.New("no connected Tree Fiddy mouse found")
}

// maxWriteLen: CoreBluetooth reports the write length directly
func maxWriteLen(c bluetooth.DeviceCharacteristic) int {
	n, err := c.GetMTU()
	if err != nil || n < 20 {
		return 20
	}
	return int(n)
}

// releasePairedMouse ends this program's use of the mouse; macOS keeps its own connection.
func releasePairedMouse(dev bluetooth.Device) { _ = dev.Disconnect() }
