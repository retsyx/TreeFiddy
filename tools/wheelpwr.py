# SPDX-License-Identifier: GPL-3.0-only
"""Is some GPIO the supply for the wheel encoder pull-ups? Drive each candidate high and watch P0.08/P0.29."""
import time
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
for p in (8, 29): cnf(p, 0x0)          # input, no pull
def wheel():
    v = o.rd(P0 + 0x510); return f"P0.08={v>>8&1} P0.29={v>>29&1}"
print("baseline (all others default/hi-Z):", wheel())
for x in (5, 6, 7, 14, 15, 17, 18, 28):
    o.wr(P0 + 0x508, 1 << x); cnf(x, 0x1)       # drive high
    time.sleep(0.005)
    w = wheel()
    v = o.rd(P0 + 0x510)
    cnf(x, 0x2)                                  # back to default (disconnected)
    print(f"P0.{x:02d} driven high -> {w}   (P0.{x:02d} reads {v>>x&1})")
