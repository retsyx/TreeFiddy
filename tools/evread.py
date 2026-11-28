# SPDX-License-Identifier: GPL-3.0-only
"""Read Linux input events from the M240 HID device and print them / running totals.
Usage: sudo evread.py <seconds> [logfile]"""
import struct, sys, time, glob, os, select
dev = None
for d in open("/proc/bus/input/devices").read().split("\n\n"):
    if "Tree Fiddy" in d:
        for tok in d.split():
            if tok.startswith("event"): dev = "/dev/input/" + tok
if not dev: sys.exit("M240 input device not found")
dur = float(sys.argv[1]); log = open(sys.argv[2], "w", buffering=1) if len(sys.argv) > 2 else sys.stdout
fd = os.open(dev, os.O_RDONLY)
FMT = "llHHi"; SZ = struct.calcsize(FMT)
names = {(2, 0): "REL_X", (2, 1): "REL_Y", (2, 8): "REL_WHEEL", (2, 11): "REL_WHEEL_HI_RES",
         (1, 0x110): "BTN_LEFT", (1, 0x111): "BTN_RIGHT", (1, 0x112): "BTN_MIDDLE"}
tot = {"REL_X": 0, "REL_Y": 0, "REL_WHEEL": 0}
t_end = time.time() + dur
log.write(f"# reading {dev}\n")
while time.time() < t_end:
    r, _, _ = select.select([fd], [], [], 0.5)
    if not r: continue
    data = os.read(fd, SZ * 64)
    for i in range(0, len(data), SZ):
        sec, usec, typ, code, val = struct.unpack(FMT, data[i:i+SZ])
        if typ == 0: continue
        n = names.get((typ, code), f"type{typ}/code{code}")
        if n in tot: tot[n] += val
        if n != "REL_WHEEL_HI_RES":
            log.write(f"{sec + usec/1e6:.3f} {n} {val}\n")
log.write(f"# final totals {tot}\n")
