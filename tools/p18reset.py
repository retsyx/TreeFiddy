# SPDX-License-Identifier: GPL-3.0-only
"""How long must P0.18 stay low before a rising edge pulls P0.07 low again? (P0.07 pull-up / pull-down)"""
import time
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
def capture(dur):
    ev, last, t0 = [], None, time.time()
    while time.time() - t0 < dur:
        v = (o.rd(P0 + 0x510) >> 7) & 1
        if v != last:
            ev.append((round((time.time() - t0) * 1000, 1), v)); last = v
    return ev
o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)
for pull, name in ((0xC, "pull-up"), (0x4, "pull-down")):
    cnf(7, pull)
    for low_s in (5, 0.5, 1, 2, 3, 5, 8):
        o.wr(P0 + 0x50C, 1 << 18); time.sleep(low_s)
        o.wr(P0 + 0x508, 1 << 18)
        ev = capture(0.3)
        time.sleep(0.2)
        print(f"P0.07 {name:9s}: P0.18 low {low_s:3.1f}s -> rise: {ev}")
cnf(7, 0x2); cnf(18, 0x2)
