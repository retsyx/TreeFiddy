# SPDX-License-Identifier: GPL-3.0-only
"""Scope P0.07 (pull-up) right after a P0.18 rising edge, using the probe firmware's waveform engine."""
import time
from probe_host import Probe, Wave, run_wave
P0 = 0x50000000
p = Probe(); o = p.o
def cnf(pin, v): o.wr(P0 + 0x700 + 4*pin, v)
def arm_and_capture(step_ticks, nsteps):
    cnf(18, 0x1); o.wr(P0 + 0x50C, 1 << 18)            # P0.18 output low
    o.wr(P0 + 0x50C, 1 << 7); cnf(7, 0x1)              # arm: P0.07 low
    time.sleep(1.0)
    cnf(7, 0xC); time.sleep(0.05)                       # P0.07 input + pull-up
    w = Wave()
    w.step(outset=1 << 18, ticks=step_ticks)             # P0.18 rising edge
    for _ in range(nsteps - 1): w.step(ticks=step_ticks)
    r = run_wave(p, w)
    o.wr(P0 + 0x50C, 1 << 18)
    return [(x >> 7) & 1 for x in r]
fine = arm_and_capture(16, 400)          # 1 us per sample, 400 us
s = "".join(map(str, fine))
print("fine (1 us/sample, first 400 us):")
for i in range(0, 400, 100): print(f"  {i:3d}us {s[i:i+100]}")
coarse = arm_and_capture(4000, 400)      # 250 us per sample, 100 ms
s = "".join(map(str, coarse))
edges = [i for i in range(1, len(coarse)) if coarse[i] != coarse[i-1]]
print("coarse (250 us/sample, 100 ms): transitions at", [f"{i*0.25:.2f}ms->{coarse[i]}" for i in edges][:40], f"({len(edges)} total)")
print("  zeros:", s.count("0"), "ones:", s.count("1"))
cnf(7, 0x2); cnf(18, 0x2)
