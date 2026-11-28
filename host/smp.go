// SPDX-License-Identifier: GPL-3.0-only

package main

// SMP (MCUmgr's Simple Management Protocol) over the updater's SMP GATT characteristic: requests are
// written without response (one request may span several ATT writes, the updater reassembles them),
// responses arrive as notifications.

import (
	"encoding/binary"
	"errors"
	"fmt"
	"sync"
	"time"

	"tinygo.org/x/bluetooth"
)

const (
	smpOpRead  = 0
	smpOpWrite = 2

	smpGroupOS    = 0
	smpGroupImage = 1

	smpCmdReset  = 5 // OS group
	smpCmdParams = 6 // OS group: MCUmgr buffer size
	smpCmdUpload = 1 // image group

	smpHeaderLen = 8
)

var errSMPTimeout = errors.New("no response from the updater")

// updaterError is an error the updater reported, or a response it should not have sent: unlike a
// lost connection or a timeout, trying again does not help.
type updaterError struct{ msg string }

func (e *updaterError) Error() string { return e.msg }

func updaterErrorf(format string, args ...any) error {
	return &updaterError{fmt.Sprintf(format, args...)}
}

type smpClient struct {
	char     bluetooth.DeviceCharacteristic
	writeLen int // largest ATT write
	bufSize  int // largest SMP packet the updater accepts
	seq      uint8

	mu   sync.Mutex
	rbuf []byte
	rx   chan []byte
}

func newSMP(char bluetooth.DeviceCharacteristic) (*smpClient, error) {
	s := &smpClient{char: char, rx: make(chan []byte, 8), bufSize: 256}
	s.writeLen = maxWriteLen(char)
	if s.writeLen < 20 {
		s.writeLen = 20
	}
	if err := char.EnableNotifications(s.notified); err != nil {
		return nil, fmt.Errorf("enabling updater notifications: %w", err)
	}
	return s, nil
}

func (s *smpClient) notified(b []byte) {
	s.mu.Lock()
	defer s.mu.Unlock()
	s.rbuf = append(s.rbuf, b...)
	for len(s.rbuf) >= smpHeaderLen {
		n := smpHeaderLen + int(binary.BigEndian.Uint16(s.rbuf[2:]))
		if len(s.rbuf) < n {
			return
		}
		pkt := append([]byte(nil), s.rbuf[:n]...)
		s.rbuf = s.rbuf[n:]
		select {
		case s.rx <- pkt:
		default:
		}
	}
}

func (s *smpClient) request(op byte, group uint16, id byte, payload []byte, timeout time.Duration) (map[string]any, error) {
	s.seq++
	pkt := []byte{op, 0, byte(len(payload) >> 8), byte(len(payload)), byte(group >> 8), byte(group), s.seq, id}
	pkt = append(pkt, payload...)
	for len(s.rx) > 0 { // drop late responses to earlier, timed-out requests
		<-s.rx
	}
	s.mu.Lock()
	s.rbuf = nil
	s.mu.Unlock()
	for off := 0; off < len(pkt); off += s.writeLen {
		if _, err := s.char.WriteWithoutResponse(pkt[off:min(off+s.writeLen, len(pkt))]); err != nil {
			return nil, err
		}
	}
	deadline := time.After(timeout)
	for {
		select {
		case r := <-s.rx:
			if r[6] != s.seq || r[7] != id || binary.BigEndian.Uint16(r[4:]) != group {
				continue
			}
			m, err := cborDecodeMap(r[smpHeaderLen:])
			if err != nil {
				return nil, updaterErrorf("updater response: %v", err)
			}
			if rc, ok := cborInt(m, "rc"); ok && rc != 0 {
				return nil, updaterErrorf("updater error %d", rc)
			}
			if e, ok := m["err"].(map[string]any); ok {
				rc, _ := cborInt(e, "rc")
				g, _ := cborInt(e, "group")
				return nil, updaterErrorf("updater error %d (group %d)", rc, g)
			}
			return m, nil
		case <-deadline:
			return nil, errSMPTimeout
		}
	}
}

// queryBufSize asks the updater for its SMP buffer size (keeps the default if unsupported).
func (s *smpClient) queryBufSize() {
	m, err := s.request(smpOpRead, smpGroupOS, smpCmdParams, cborEncode(nil), 3*time.Second)
	if err != nil {
		return
	}
	if n, ok := cborInt(m, "buf_size"); ok && n >= 128 {
		s.bufSize = int(n)
	}
}

// upload writes img into the mouse firmware slot. The first chunk makes the updater erase the slot,
// which takes a few seconds.
func (s *smpClient) upload(img *firmwareImage, progress func(done, total int)) error {
	total := len(img.data)
	off := 0
	retries := 0
	for off < total {
		var m cborMap
		timeout := 5 * time.Second
		if off == 0 {
			m = cborMap{{"image", 0}, {"len", total}, {"off", 0}, {"sha", img.sha[:]}}
			timeout = 60 * time.Second
		} else {
			m = cborMap{{"off", off}}
		}
		// Fill the updater's buffer: header + map + "data" key + byte-string head (<= 3 bytes) + data
		room := s.bufSize - smpHeaderLen - len(cborEncode(m)) - 5 - 3 - 8
		n := min(room, total-off)
		if n <= 0 {
			return updaterErrorf("updater buffer too small (%d bytes)", s.bufSize)
		}
		m = append(m, cborPair{"data", img.data[off : off+n]})
		resp, err := s.request(smpOpWrite, smpGroupImage, smpCmdUpload, cborEncode(m), timeout)
		if errors.Is(err, errSMPTimeout) && retries < 5 {
			retries++
			continue // resend; the updater answers with the offset it expects
		}
		if err != nil {
			return err
		}
		next, ok := cborInt(resp, "off")
		if !ok || next < 0 || next > int64(total) {
			return updaterErrorf("unexpected upload response %v", resp)
		}
		off, retries = int(next), 0
		progress(off, total)
	}
	return nil
}

// reset restarts the mouse; MCUboot then checks the new image and starts it.
func (s *smpClient) reset() {
	_, _ = s.request(smpOpWrite, smpGroupOS, smpCmdReset, cborEncode(nil), 3*time.Second)
}
