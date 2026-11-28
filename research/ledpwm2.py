# SPDX-License-Identifier: GPL-3.0-only
"""Hold P0.18 HIGH, PWM P0.07 over a range of frequencies/duties (probe firmware cmd 8). Loops."""
import sys, time, os
from probe_host import Probe
P0 = 0x50000000
p = Probe(); o = p.o
dur = float(sys.argv[1]); hold = int(sys.argv[2]) if len(sys.argv) > 2 else 1500
# (high ticks, low ticks) for P0.07 @16 MHz
CFG = [(144000, 16000), (14400, 1600), (1440, 160), (288, 32),       # 100 Hz..50 kHz, 90% high
       (80000, 80000), (8000, 8000), (800, 800), (160, 160),          # 100 Hz..50 kHz, 50%
       (16000, 144000), (1600, 14400), (160, 1440)]                   # 100 Hz..10 kHz, 10% high
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
log = open("ledpwm2.log", "w", buffering=1)
o.wr(P0 + 0x508, 1 << 18); o.wr(P0 + 0x700 + 4*18, 0x301)   # P0.18 high (high drive)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for hi, lo in CFG:
        if os.path.exists("/tmp/stopled"): break
        log.write(f"{time.time():.1f} P0.07 {16e3/(hi+lo):.2f} kHz, {100*hi/(hi+lo):.0f}% high\n")
        p.call(8, 1 << 7, hi, hold, 0, lo, 0xC, timeout=10)    # restore P0.07 to pull-up input
    time.sleep(1.0)
o.wr(P0 + 0x700 + 4*18, 0x2); o.wr(P0 + 0x700 + 4*7, 0x2)
