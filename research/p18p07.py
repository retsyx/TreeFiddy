# SPDX-License-Identifier: GPL-3.0-only
"""Electrical interaction between P0.18 and P0.07: drive one, sample the other (no pull) over time."""
import time
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
def rd(p): return (o.rd(P0 + 0x510) >> p) & 1
def drive(p, lvl): o.wr(P0 + (0x508 if lvl else 0x50C), 1 << p); cnf(p, 0x1)
def watch(sense, label, n=12):
    seq = []
    t0 = time.time()
    for i in range(n):
        seq.append(f"{time.time()-t0:4.2f}:{rd(sense)}")
        time.sleep(0.04)
    print(f"  {label:34s} P0.{sense:02d}: " + " ".join(seq))
for sense, drv in ((7, 18), (18, 7)):
    for pull, pname in ((0x0, "no-pull"), (0x4, "pull-down"), (0xC, "pull-up")):
        print(f"sense P0.{sense:02d} ({pname}), drive P0.{drv:02d}:")
        cnf(sense, pull); cnf(drv, 0x2); time.sleep(0.3)
        watch(sense, f"P0.{drv:02d} released (baseline)")
        drive(drv, 1); watch(sense, f"P0.{drv:02d} driven HIGH")
        cnf(drv, 0x2); watch(sense, f"P0.{drv:02d} released")
        drive(drv, 0); watch(sense, f"P0.{drv:02d} driven LOW")
        cnf(drv, 0x2)
cnf(7, 0x2); cnf(18, 0x2)
