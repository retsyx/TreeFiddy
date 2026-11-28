# SPDX-License-Identifier: GPL-3.0-only
"""Does driving any unknown pin change VDD (i.e. control the boost converter's output)?
VDD is inferred from the battery/VDD ratio measured by COMP (battery on AIN2 = P0.04 is stable)."""
import time
from ocd import OCD
P0 = 0x50000000; COMP = 0x40013000
o = OCD()

def comp_th(psel, refsel):
    o.wr(COMP + 0x500, 0)
    o.wr(COMP + 0x504, psel); o.wr(COMP + 0x508, refsel)
    o.wr(COMP + 0x534, 0); o.wr(COMP + 0x538, 0)
    o.wr(COMP + 0x500, 2)
    lo, hi = -1, 63
    while lo < hi:
        mid = (lo + hi + 1) // 2
        o.wr(COMP + 0x530, (mid << 8) | mid)
        o.wr(COMP + 0x100, 0); o.wr(COMP + 0x000, 1)
        for _ in range(50):
            if o.rd(COMP + 0x100): break
        o.wr(COMP + 0x008, 1)
        r = o.rd(COMP + 0x400) & 1
        o.wr(COMP + 0x004, 1)
        if r: lo = mid
        else: hi = mid - 1
    o.wr(COMP + 0x500, 0)
    return lo

def measure():
    vbat = (comp_th(2, 1) + 1.5) / 64 * 1.8          # AIN2 vs internal 1.8 V
    th_vdd = comp_th(2, 4)                            # AIN2 vs VDD
    vdd = vbat * 64 / (th_vdd + 1.5)
    return vbat, vdd, th_vdd

def cnf(p, v): o.wr(P0 + 0x700 + 4 * p, v)

vb, vd, t = measure()
print(f"baseline: VBAT={vb:.3f} V  VDD~{vd:.3f} V  (th_vdd={t})")
for x in (5, 6, 7, 14, 15, 18, 28):
    for lvl in (0, 1):
        o.wr(P0 + (0x508 if lvl else 0x50C), 1 << x); cnf(x, 0x1)
        time.sleep(0.05)
        vb, vd, t = measure()
        cnf(x, 0x2)
        time.sleep(0.05)
        print(f"P0.{x:02d} driven {lvl}: VBAT={vb:.3f} V  VDD~{vd:.3f} V  (th_vdd={t})")
vb, vd, t = measure()
print(f"final:    VBAT={vb:.3f} V  VDD~{vd:.3f} V  (th_vdd={t})")
