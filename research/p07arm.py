# SPDX-License-Identifier: GPL-3.0-only
"""Does pulling P0.07 low (pull-down or driven) before a P0.18 rising edge re-arm the P0.07 pulse?"""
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
o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)          # P0.18 low
for arm, name in (("pd", "P0.07 pull-down 1 s"), ("drv0", "P0.07 driven low 1 s"),
                  ("pd", "P0.07 pull-down 1 s"), ("none", "no arming (pull-up kept)"),
                  ("drv0", "P0.07 driven low 1 s"), ("float", "P0.07 floating 1 s")):
    o.wr(P0 + 0x50C, 1 << 18)                     # P0.18 low
    if arm == "pd": cnf(7, 0x4)
    elif arm == "drv0": o.wr(P0 + 0x50C, 1 << 7); cnf(7, 0x1)
    elif arm == "float": cnf(7, 0x0)
    time.sleep(1.0)
    cnf(7, 0xC)                                   # P0.07 pull-up
    pre = capture(0.3)
    o.wr(P0 + 0x508, 1 << 18)                     # P0.18 rising
    ev = capture(0.3)
    print(f"{name:26s}: pull-up settle {pre} | after P0.18 rise {ev}")
cnf(7, 0x2); cnf(18, 0x2)
