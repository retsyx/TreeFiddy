# SPDX-License-Identifier: GPL-3.0-only
"""Merge a release build's images into one hex for SWD flashing (called by scripts/build.sh).

Each partition (MCUboot, mouse firmware slot0, updater slot1) is written completely, with unused flash
filled with 0xFF: flashing then also erases the slot trailers, so no stale "image checked" mark from
an earlier image survives and MCUboot hash-checks each new image once.

Usage: merge_images.py <release build dir> <output.hex>
"""
import re
import sys

from intelhex import IntelHex

IMAGES = (("mcuboot", "zephyr.hex"), ("m240", "zephyr.signed.hex"), ("updater", "zephyr.signed.hex"))


def code_partition(build, image):
    """Address and size of the image's devicetree code partition (zephyr,code-partition)."""
    dt = open(f"{build}/{image}/zephyr/include/generated/zephyr/devicetree_generated.h").read()
    node = re.search(r"#define DT_CHOSEN_zephyr_code_partition\s+(\w+)", dt).group(1)
    reg = [int(re.search(rf"#define {node}_REG_IDX_0_VAL_{f} (\d+)", dt).group(1)) for f in ("ADDRESS", "SIZE")]
    return reg[0], reg[1]


build, output = sys.argv[1:3]
merged = IntelHex()
for image, hexfile in IMAGES:
    start, size = code_partition(build, image)
    part = IntelHex()
    part.puts(start, b"\xff" * size)
    data = IntelHex(f"{build}/{image}/zephyr/{hexfile}")
    if data.minaddr() < start or data.maxaddr() >= start + size:
        raise SystemExit(f"{image} does not fit its partition 0x{start:x}+0x{size:x}")
    part.merge(data, overlap="replace")
    merged.merge(part, overlap="error")
merged.write_hex_file(output)
