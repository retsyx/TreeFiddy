// SPDX-License-Identifier: GPL-3.0-only

package main

// Minimal CBOR (RFC 8949) for SMP: encodes maps with text keys and unsigned / byte-string / text /
// bool values; decodes the subset Zephyr's MCUmgr responses use, including indefinite lengths.

import (
	"encoding/binary"
	"errors"
	"fmt"
	"math"
)

type cborPair struct {
	key   string
	value any
}

// cborMap is an ordered map: SMP keeps the field order readable in traces.
type cborMap []cborPair

func cborHead(major byte, n uint64) []byte {
	switch {
	case n < 24:
		return []byte{major<<5 | byte(n)}
	case n <= math.MaxUint8:
		return []byte{major<<5 | 24, byte(n)}
	case n <= math.MaxUint16:
		return binary.BigEndian.AppendUint16([]byte{major<<5 | 25}, uint16(n))
	case n <= math.MaxUint32:
		return binary.BigEndian.AppendUint32([]byte{major<<5 | 26}, uint32(n))
	default:
		return binary.BigEndian.AppendUint64([]byte{major<<5 | 27}, n)
	}
}

func cborEncode(m cborMap) []byte {
	out := cborHead(5, uint64(len(m)))
	for _, p := range m {
		out = append(out, cborHead(3, uint64(len(p.key)))...)
		out = append(out, p.key...)
		switch v := p.value.(type) {
		case int:
			out = append(out, cborHead(0, uint64(v))...)
		case uint64:
			out = append(out, cborHead(0, v)...)
		case []byte:
			out = append(out, cborHead(2, uint64(len(v)))...)
			out = append(out, v...)
		case string:
			out = append(out, cborHead(3, uint64(len(v)))...)
			out = append(out, v...)
		case bool:
			if v {
				out = append(out, 0xf5)
			} else {
				out = append(out, 0xf4)
			}
		default:
			panic(fmt.Sprintf("cbor: unsupported type %T", v))
		}
	}
	return out
}

var errCBOR = errors.New("malformed CBOR")

type cborDecoder struct {
	b []byte
	p int
}

const cborBreak = 0xff

// head returns the major type, the argument and whether the length is indefinite.
func (d *cborDecoder) head() (major byte, arg uint64, indefinite bool, err error) {
	if d.p >= len(d.b) {
		return 0, 0, false, errCBOR
	}
	ib := d.b[d.p]
	d.p++
	major, info := ib>>5, ib&0x1f
	switch {
	case info < 24:
		return major, uint64(info), false, nil
	case info == 31:
		return major, 0, true, nil
	case info > 27:
		return 0, 0, false, errCBOR
	}
	n := 1 << (info - 24)
	if d.p+n > len(d.b) {
		return 0, 0, false, errCBOR
	}
	for _, c := range d.b[d.p : d.p+n] {
		arg = arg<<8 | uint64(c)
	}
	d.p += n
	return major, arg, false, nil
}

func (d *cborDecoder) atBreak() bool {
	if d.p < len(d.b) && d.b[d.p] == cborBreak {
		d.p++
		return true
	}
	return false
}

func (d *cborDecoder) bytes(arg uint64, indefinite bool, major byte) ([]byte, error) {
	if !indefinite {
		if uint64(len(d.b)-d.p) < arg {
			return nil, errCBOR
		}
		v := d.b[d.p : d.p+int(arg)]
		d.p += int(arg)
		return v, nil
	}
	var out []byte
	for !d.atBreak() {
		m, a, ind, err := d.head()
		if err != nil || m != major || ind {
			return nil, errCBOR
		}
		chunk, err := d.bytes(a, false, major)
		if err != nil {
			return nil, err
		}
		out = append(out, chunk...)
	}
	return out, nil
}

// value decodes one item: uint64, int64, []byte, string, bool, nil, []any or map[string]any.
func (d *cborDecoder) value() (any, error) {
	major, arg, ind, err := d.head()
	if err != nil {
		return nil, err
	}
	switch major {
	case 0:
		return arg, nil
	case 1:
		return -1 - int64(arg), nil
	case 2, 3:
		v, err := d.bytes(arg, ind, major)
		if err != nil {
			return nil, err
		}
		if major == 3 {
			return string(v), nil
		}
		return v, nil
	case 4:
		var arr []any
		for i := uint64(0); ind || i < arg; i++ {
			if ind && d.atBreak() {
				break
			}
			v, err := d.value()
			if err != nil {
				return nil, err
			}
			arr = append(arr, v)
		}
		return arr, nil
	case 5:
		m := map[string]any{}
		for i := uint64(0); ind || i < arg; i++ {
			if ind && d.atBreak() {
				break
			}
			k, err := d.value()
			if err != nil {
				return nil, err
			}
			v, err := d.value()
			if err != nil {
				return nil, err
			}
			if ks, ok := k.(string); ok {
				m[ks] = v
			}
		}
		return m, nil
	case 6: // tag: return the tagged item
		return d.value()
	case 7:
		switch arg {
		case 20:
			return false, nil
		case 21:
			return true, nil
		case 22, 23:
			return nil, nil
		}
		return nil, nil // floats and other simple values are not used by SMP
	}
	return nil, errCBOR
}

func cborDecodeMap(b []byte) (map[string]any, error) {
	d := cborDecoder{b: b}
	v, err := d.value()
	if err != nil {
		return nil, err
	}
	m, ok := v.(map[string]any)
	if !ok {
		return nil, errCBOR
	}
	return m, nil
}

// cborInt returns an integer field of a decoded map.
func cborInt(m map[string]any, key string) (int64, bool) {
	switch v := m[key].(type) {
	case uint64:
		return int64(v), true
	case int64:
		return v, true
	}
	return 0, false
}
