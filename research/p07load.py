# SPDX-License-Identifier: GPL-3.0-only
"""Drive P0.07 high (standard vs high drive) and raise P0.18 (after >=1.5 s low); read P0.07's pad level
via its input buffer while driving: 0 = the external load pulls the pad below VIL despite our drive."""
import time
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
def pad7(): return (o.rd(P0 + 0x510) >> 7) & 1
for drive, name in ((0x001, "standard S0S1"), (0x301, "high-drive H0H1")):
    cnf(18, 0x2); o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)          # P0.18 low
    o.wr(P0 + 0x508, 1 << 7); cnf(7, drive)                          # P0.07 driven high
    time.sleep(1.5)
    before = pad7()
    o.wr(P0 + 0x508, 1 << 18)                                        # P0.18 rising
    seq, t0, last = [], time.time(), None
    while time.time() - t0 < 1.0:
        v = pad7()
        if v != last: seq.append((round((time.time() - t0) * 1000, 1), v)); last = v
    print(f"P0.07 {name}: pad before={before}; after P0.18 rise (ms, pad): {seq}")
    o.wr(P0 + 0x50C, 1 << 18)
    cnf(7, 0x2)
cnf(18, 0x2)
