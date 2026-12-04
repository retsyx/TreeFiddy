// SPDX-License-Identifier: GPL-3.0-only

package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"
	"text/tabwriter"

	"tinygo.org/x/bluetooth"
)

var (
	// The mouse firmware's settings service (firmware/m240/src/config.c), in release and debug builds
	configServiceUUID = mustUUID("aacb0010-7758-4ab2-a227-5f29afbf6455")
	configCharUUID    = mustUUID("aacb0011-7758-4ab2-a227-5f29afbf6455")
)

const cmdRestoreDefaults = 0xff

// Setting types in the table; the tool treats types it does not know as numbers
const (
	typeOnOff  = 0
	typeButton = 2 // a button's function, named by buttonFunctions
)

// buttonFunctions names the values of button settings (enum btn_fn in firmware/m240/src/app.h)
var buttonFunctions = []string{"left", "right", "middle", "pair", "none"}

// setting is one entry of the table the mouse describes its settings with
type setting struct {
	index                int
	kind                 int
	value, def, min, max int
	name, desc           string
}

func (s *setting) format(v int) string {
	switch {
	case s.kind == typeOnOff && v != 0:
		return "on"
	case s.kind == typeOnOff:
		return "off"
	case s.kind == typeButton && v >= 0 && v < len(buttonFunctions):
		return buttonFunctions[v]
	}
	return strconv.Itoa(v)
}

// choices are the names a button setting takes
func (s *setting) choices() []string {
	var names []string
	for v := s.min; v <= s.max; v++ {
		names = append(names, s.format(v))
	}
	return names
}

func (s *setting) parse(text string) (int, error) {
	switch s.kind {
	case typeOnOff:
		switch strings.ToLower(text) {
		case "on", "yes", "y", "true", "1":
			return 1, nil
		case "off", "no", "n", "false", "0":
			return 0, nil
		}
		return 0, fmt.Errorf("%s: expected on or off, not %q", s.name, text)
	case typeButton:
		for i, name := range s.choices() {
			if strings.EqualFold(text, name) {
				return s.min + i, nil
			}
		}
		return 0, fmt.Errorf("%s: expected one of %s, not %q", s.name, strings.Join(s.choices(), ", "), text)
	}
	v, err := strconv.Atoi(text)
	if err != nil || v < s.min || v > s.max {
		return 0, fmt.Errorf("%s: expected a number from %d to %d, not %q", s.name, s.min, s.max, text)
	}
	return v, nil
}

// valid describes the values a setting takes (-list)
func (s *setting) valid() string {
	switch s.kind {
	case typeOnOff:
		return "on/off"
	case typeButton:
		return strings.Join(s.choices(), "/")
	}
	return fmt.Sprintf("%d-%d", s.min, s.max)
}

// readSettings reads and decodes the table: format 1, count, then per setting type (0 = on/off,
// 1 = number, 2 = button), value, default, min, max (int16 LE), name and description (each
// length-prefixed).
func readSettings(c bluetooth.DeviceCharacteristic) ([]setting, error) {
	buf := make([]byte, 512)
	n, err := c.Read(buf)
	if err != nil {
		return nil, fmt.Errorf("reading the settings: %w", err)
	}
	b := buf[:n]
	if len(b) < 2 || b[0] != 1 {
		return nil, fmt.Errorf("unknown settings format %x", b)
	}
	count := int(b[1])
	b = b[2:]
	truncated := errors.New("settings table truncated")
	str := func() (string, error) {
		if len(b) < 1 || len(b) < 1+int(b[0]) {
			return "", truncated
		}
		s := string(b[1 : 1+int(b[0])])
		b = b[1+int(b[0]):]
		return s, nil
	}
	list := make([]setting, count)
	for i := range list {
		if len(b) < 9 {
			return nil, truncated
		}
		i16 := func(off int) int { return int(int16(binary.LittleEndian.Uint16(b[off:]))) }
		list[i] = setting{index: i, kind: int(b[0]), value: i16(1), def: i16(3), min: i16(5), max: i16(7)}
		b = b[9:]
		if list[i].name, err = str(); err != nil {
			return nil, err
		}
		if list[i].desc, err = str(); err != nil {
			return nil, err
		}
	}
	return list, nil
}

// openSettings finds the settings characteristic of the connected mouse and reads the table.
func openSettings(dev bluetooth.Device) (bluetooth.DeviceCharacteristic, []setting, error) {
	none := bluetooth.DeviceCharacteristic{}
	svcs, err := dev.DiscoverServices([]bluetooth.UUID{configServiceUUID})
	if err != nil || len(svcs) == 0 {
		return none, nil, errors.New("the mouse has no settings service: update its firmware first")
	}
	chars, err := svcs[0].DiscoverCharacteristics([]bluetooth.UUID{configCharUUID})
	if err != nil || len(chars) == 0 {
		return none, nil, errors.New("settings service without its characteristic")
	}
	list, err := readSettings(chars[0])
	return chars[0], list, err
}

func findSetting(list []setting, name string) (*setting, error) {
	for i := range list {
		if strings.EqualFold(list[i].name, name) {
			return &list[i], nil
		}
	}
	return nil, fmt.Errorf("unknown setting %q", name)
}

// listSettings prints the settings as a table (-list).
func listSettings(dev bluetooth.Device) error {
	_, list, err := openSettings(dev)
	if err != nil {
		return err
	}
	w := tabwriter.NewWriter(os.Stdout, 0, 0, 2, ' ', 0)
	fmt.Fprintln(w, "SETTING\tVALUE\tDEFAULT\tRANGE\tDESCRIPTION")
	for i := range list {
		s := &list[i]
		fmt.Fprintf(w, "%s\t%s\t%s\t%s\t%s\n", s.name, s.format(s.value), s.format(s.def), s.valid(), s.desc)
	}
	return w.Flush()
}

// getSettings prints the named settings, or all of them, as name=value lines (-get): the form that
// -set takes, so the output can be fed back.
func getSettings(dev bluetooth.Device, names []string) error {
	_, list, err := openSettings(dev)
	if err != nil {
		return err
	}
	var which []*setting
	for _, n := range names {
		s, err := findSetting(list, n)
		if err != nil {
			return err
		}
		which = append(which, s)
	}
	if len(names) == 0 {
		for i := range list {
			which = append(which, &list[i])
		}
	}
	for _, s := range which {
		fmt.Printf("%s=%s\n", s.name, s.format(s.value))
	}
	return nil
}

// setSettings applies "name=value" and "defaults" arguments in the order given, after checking all
// of them and asking for the mouse's password if it has one, then prints the changed settings as the
// mouse now has them (-set).
func setSettings(dev bluetooth.Device, args []string) error {
	c, list, err := openSettings(dev)
	if err != nil {
		return err
	}
	var writes [][]byte
	changed := make([]bool, len(list))
	for _, arg := range args {
		if arg == "defaults" {
			writes = append(writes, []byte{cmdRestoreDefaults})
			for i := range changed {
				changed[i] = true
			}
			continue
		}
		name, text, ok := strings.Cut(arg, "=")
		if !ok {
			return fmt.Errorf("%q: expected name=value or defaults", arg)
		}
		s, err := findSetting(list, name)
		if err != nil {
			return err
		}
		v, err := s.parse(text)
		if err != nil {
			return err
		}
		writes = append(writes, []byte{byte(s.index), byte(v), byte(v >> 8)})
		changed[s.index] = true
	}
	key, err := unlock(dev)
	if err != nil {
		return err
	}
	for _, w := range writes {
		if _, err := c.Write(append(w, key...)); err != nil {
			return fmt.Errorf("changing the settings: %w", err)
		}
	}
	if list, err = readSettings(c); err != nil {
		return err
	}
	for i := range list {
		if i < len(changed) && changed[i] {
			fmt.Printf("%s=%s\n", list[i].name, list[i].format(list[i].value))
		}
	}
	return nil
}
