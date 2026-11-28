# SPDX-License-Identifier: GPL-3.0-only
"""Time the P0.07 low pulse that follows a P0.18 rising edge (P0.07 with pull-up), at ~2 kHz."""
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
cnf(7, 0xC)                     # P0.07 input + pull-up
for low_ms in (1000, 300, 100, 30, 10):
    cnf(18, 0x2); o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)      # P0.18 low
    time.sleep(low_ms / 1000)
    o.wr(P0 + 0x508, 1 << 18)                                   # P0.18 rising edge
    ev = capture(0.4)
    print(f"P0.18 low for {low_ms:4d} ms then HIGH -> P0.07 edges (ms, level): {ev}")
    o.wr(P0 + 0x50C, 1 << 18)                                   # P0.18 falling edge
    ev = capture(0.2)
    print(f"                       then LOW  -> P0.07 edges (ms, level): {ev}")
cnf(18, 0x2); cnf(7, 0x2)
