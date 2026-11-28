// SPDX-License-Identifier: GPL-3.0-only

package main

// MCUboot image files (bootutil/image.h): a 32-byte header, the image, then TLVs that include the
// image's SHA-256. scripts/build.sh --release produces them (build/treefiddy-<version>.bin).

import (
	"bytes"
	"crypto/sha256"
	"encoding/binary"
	"fmt"
	"os"
)

const (
	imageMagic     = 0x96f3b83d
	tlvInfoMagic   = 0x6907
	tlvSHA256      = 0x10
	imageROMFixed  = 0x100
	imageHeaderLen = 32

	// slot0_partition in firmware/m240/boards/logitech/m240/m240.dts
	slot0Address = 0x3000
	slot0Size    = 0x26000
)

type firmwareImage struct {
	data    []byte
	version string
	sha     [32]byte // SHA-256 of the whole file, sent with the first upload chunk
}

func loadImage(path string, force bool) (*firmwareImage, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	notImage := fmt.Errorf("%s is not a Tree Fiddy firmware image (build one with scripts/build.sh --release)", path)
	if len(data) < imageHeaderLen || binary.LittleEndian.Uint32(data) != imageMagic {
		return nil, notImage
	}
	le16 := func(o int) int { return int(binary.LittleEndian.Uint16(data[o:])) }
	le32 := func(o int) int { return int(binary.LittleEndian.Uint32(data[o:])) }
	loadAddr, hdrSize, protSize, imgSize, flags := le32(4), le16(8), le16(10), le32(12), le32(16)
	version := fmt.Sprintf("%d.%d.%d", data[20], data[21], le16(22))

	// The hash covers header, image and protected TLVs; the unprotected TLV area follows them.
	tlvOff := hdrSize + imgSize + protSize
	if tlvOff+4 > len(data) || le16(tlvOff) != tlvInfoMagic || tlvOff+le16(tlvOff+2) > len(data) {
		return nil, fmt.Errorf("%s: truncated or damaged image", path)
	}
	end := tlvOff + le16(tlvOff+2)
	want := sha256.Sum256(data[:tlvOff])
	hashOK := false
	for p := tlvOff + 4; p+4 <= end; {
		t, l := le16(p), le16(p+2)
		if p+4+l > end {
			break
		}
		if t == tlvSHA256 && bytes.Equal(data[p+4:p+4+l], want[:]) {
			hashOK = true
		}
		p += 4 + l
	}
	if !hashOK {
		return nil, fmt.Errorf("%s: image hash does not match its contents (damaged file)", path)
	}
	data = data[:end]
	if len(data) > slot0Size {
		return nil, fmt.Errorf("%s: image is %d bytes, larger than the mouse's %d-byte firmware slot", path, len(data), slot0Size)
	}
	if !force && (flags&imageROMFixed == 0 || loadAddr != slot0Address) {
		return nil, fmt.Errorf("%s is not built for the mouse firmware slot (address 0x%x, expected 0x%x)"+
			" - it may be the updater or another device's image; -force uploads it anyway", path, loadAddr, slot0Address)
	}
	return &firmwareImage{data: data, version: version, sha: sha256.Sum256(data)}, nil
}
