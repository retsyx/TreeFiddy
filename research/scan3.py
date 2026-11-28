# SPDX-License-Identifier: GPL-3.0-only
"""3-wire PixArt pin scan via the probe firmware (cmd 10): read registers on every NCS/SCLK/SDIO triple of candidate
pins, other candidates pulled up, then down; prints the triples that answer ("consistent" = repeatable, distinct)."""
from probe_host import Probe
p = Probe()
CAND = [2,3,4,5,6,14,15,20,28]
mask = sum(1 << x for x in CAND)
for others, name in ((0xC, "others pulled UP"), (0x4, "others pulled DOWN")):
    n = p.call(10, mask, others, timeout=60)[0]
    data = p.buf(2 * n)
    print(f"--- {name}: {n} triples")
    hits = 0
    for i in range(n):
        c, a, b = data[2*i] >> 16, (data[2*i] >> 8) & 0xFF, data[2*i] & 0xFF
        r = [(data[2*i+1] >> (8*k)) & 0xFF for k in range(4)]
        if r in ([0xFF]*4, [0]*4, [0, 0xFF, 0, 0xFF]): continue
        hits += 1
        flag = "  <== consistent" if (r[0] == r[2] and r[1] == r[3] and r[0] != r[1]) else ""
        print(f"NCS=P0.{c:02d} SCLK=P0.{a:02d} SDIO=P0.{b:02d}: {r[0]:02x} {r[1]:02x} {r[2]:02x} {r[3]:02x}{flag}")
    print("hits:", hits)
