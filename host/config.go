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

// setting is one entry of the table the mouse describes its settings with
type setting struct {
	index                int
	onOff                bool
	value, def, min, max int
	name, desc           string
}

func (s *setting) format(v int) string {
	if !s.onOff {
		return strconv.Itoa(v)
	}
	if v != 0 {
		return "on"
	}
	return "off"
}

func (s *setting) parse(text string) (int, error) {
	if s.onOff {
		switch strings.ToLower(text) {
		case "on", "yes", "y", "true", "1":
			return 1, nil
		case "off", "no", "n", "false", "0":
			return 0, nil
		}
		return 0, fmt.Errorf("%s: expected on or off, not %q", s.name, text)
	}
	v, err := strconv.Atoi(text)
	if err != nil || v < s.min || v > s.max {
		return 0, fmt.Errorf("%s: expected a number from %d to %d, not %q", s.name, s.min, s.max, text)
	}
	return v, nil
}

// readSettings reads and decodes the table: format 1, count, then per setting type (0 = on/off),
// value, default, min, max (int16 LE), name and description (each length-prefixed).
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
		list[i] = setting{index: i, onOff: b[0] == 0, value: i16(1), def: i16(3), min: i16(5), max: i16(7)}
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

func printSettings(list []setting) {
	w := tabwriter.NewWriter(os.Stdout, 0, 0, 2, ' ', 0)
	fmt.Fprintln(w, "SETTING\tVALUE\tDEFAULT\tRANGE\tDESCRIPTION")
	for i := range list {
		s := &list[i]
		rng := "on/off"
		if !s.onOff {
			rng = fmt.Sprintf("%d-%d", s.min, s.max)
		}
		fmt.Fprintf(w, "%s\t%s\t%s\t%s\t%s\n", s.name, s.format(s.value), s.format(s.def), rng, s.desc)
	}
	w.Flush()
}

// configure applies changes ("name=value" or "defaults", in the order given) and lists the settings.
// Every argument is checked before anything is changed.
func configure(dev bluetooth.Device, args []string) error {
	svcs, err := dev.DiscoverServices([]bluetooth.UUID{configServiceUUID})
	if err != nil || len(svcs) == 0 {
		return errors.New("the mouse has no settings service: update its firmware first")
	}
	chars, err := svcs[0].DiscoverCharacteristics([]bluetooth.UUID{configCharUUID})
	if err != nil || len(chars) == 0 {
		return errors.New("settings service without its characteristic")
	}
	c := chars[0]
	list, err := readSettings(c)
	if err != nil {
		return err
	}
	var writes [][]byte
	for _, arg := range args {
		if arg == "defaults" {
			writes = append(writes, []byte{cmdRestoreDefaults})
			continue
		}
		name, text, ok := strings.Cut(arg, "=")
		if !ok {
			return fmt.Errorf("%q: expected name=value or defaults", arg)
		}
		var s *setting
		for i := range list {
			if strings.EqualFold(list[i].name, name) {
				s = &list[i]
			}
		}
		if s == nil {
			return fmt.Errorf("unknown setting %q", name)
		}
		v, err := s.parse(text)
		if err != nil {
			return err
		}
		writes = append(writes, []byte{byte(s.index), byte(v), byte(v >> 8)})
	}
	for _, w := range writes {
		if _, err := c.Write(w); err != nil {
			return fmt.Errorf("changing the settings: %w", err)
		}
	}
	if len(writes) > 0 {
		if list, err = readSettings(c); err != nil {
			return err
		}
	}
	printSettings(list)
	return nil
}
