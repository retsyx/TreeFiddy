# SPDX-License-Identifier: GPL-3.0-only
"""Characterise the 'bus keeper' behaviour on candidate sensor pins."""
from probe_host import Probe, Wave, run_wave
p = Probe()
P0 = 0x50000000
def cnf(pin, v): p.o.wr(P0 + 0x700 + 4*pin, v)
for pin in (7, 18, 17):
    for pull, pname in ((0x0, "nopull"), (0xC, "pullup"), (0x4, "pulldn")):
        res = []
        for lvl in (1, 0):
            cnf(pin, pull)                       # input, connected, chosen pull
            w = Wave()
            m = 1 << pin
            w.step(outset=m if lvl else 0, outclr=0 if lvl else m, dirset=m, ticks=160)   # drive 10us
            w.step(dirclr=m, ticks=16)            # release, sample after 1us
            for _ in range(5): w.step(ticks=320)  # +20us each
            r = run_wave(p, w)
            res.append(f"drive{lvl}->" + "".join(str(x >> pin & 1) for x in r[1:]))
        print(f"P0.{pin:02d} {pname}: " + "  ".join(res))
    cnf(pin, 0xC)
