# SPDX-License-Identifier: GPL-3.0-only
"""Arm (P0.07 low 1 s), then drive P0.07 HIGH (std / high drive) and raise P0.18: does the pad still get pulled low?"""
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
for drive, name in ((0xC, "pull-up (13k)"), (0x001, "driven high S0S1"), (0x301, "driven high H0H1"), (0xC, "pull-up (13k)")):
    o.wr(P0 + 0x50C, 1 << 18)
    o.wr(P0 + 0x50C, 1 << 7); cnf(7, 0x1); time.sleep(1.0)       # arm: P0.07 low
    if drive == 0xC: cnf(7, 0xC)
    else: o.wr(P0 + 0x508, 1 << 7); cnf(7, drive)
    time.sleep(0.05)
    o.wr(P0 + 0x508, 1 << 18)
    print(f"{name:18s}: after P0.18 rise (ms, P0.07 pad): {capture(0.25)}")
cnf(7, 0x2); cnf(18, 0x2)
