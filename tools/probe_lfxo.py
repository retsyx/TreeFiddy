# SPDX-License-Identifier: GPL-3.0-only
"""Is a 32.768 kHz crystal fitted? Release XL1/XL2 (P0.00/P0.01), start LFCLK from the crystal and wait up to
3 s for LFCLKSTARTED. Halts the CPU; no firmware needed."""
import time
from ocd import OCD
o = OCD(); o.cmd("halt")
P0 = 0x50000000
for p in (0, 1): o.wr(P0 + 0x700 + 4*p, 0x2)   # reset value: input buffer disconnected, no pull
CLK = 0x40000000
o.wr(CLK+0x00C, 1); time.sleep(0.05)
o.wr(CLK+0x104, 0); o.wr(CLK+0x518, 1); o.wr(CLK+0x008, 1)
t0 = time.time(); ev = 0
while time.time() - t0 < 3.0:
    ev = o.rd(CLK+0x104)
    if ev: break
    time.sleep(0.02)
print(f"LFXO: EVENTS_LFCLKSTARTED={ev} after {time.time()-t0:.2f}s  LFCLKSTAT=0x{o.rd(CLK+0x418):08x}  LFCLKSRCCOPY=0x{o.rd(CLK+0x41C):x}")
o.wr(CLK+0x00C, 1)
