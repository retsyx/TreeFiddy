# SPDX-License-Identifier: GPL-3.0-only
"""2-wire PixArt pin scan via the probe firmware (cmd 4): read registers 0/1 on every SCLK/SDIO pair of candidate
pins, other candidates pulled down, then up; prints the pairs that answer ("consistent" = repeatable, distinct)."""
import sys
from probe_host import Probe
p = Probe()
print("ping:", p.call(1, 41)[0])
CAND = [2,3,4,5,6,7,14,15,17,18,20,28]
mask = sum(1 << x for x in CAND)
for others, name in ((0x4, "others pulled DOWN"), (0xC, "others pulled UP")):
    n = p.call(4, mask, others, 10, 2000, timeout=30)[0]
    data = p.buf(2 * n)
    print(f"--- {name}: {n} pairs")
    for i in range(n):
        a, b = data[2*i] >> 8, data[2*i] & 0xFF
        r = [(data[2*i+1] >> (8*k)) & 0xFF for k in range(4)]
        if r == [0xFF]*4 or r == [0]*4: continue
        flag = "  <== consistent" if (r[0] == r[2] and r[1] == r[3] and r[0] != r[1]) else ""
        print(f"SCLK=P0.{a:02d} SDIO=P0.{b:02d}: reg0={r[0]:02x} reg1={r[1]:02x} reg0={r[2]:02x} reg1={r[3]:02x}{flag}")
