# SPDX-License-Identifier: GPL-3.0-only
"""Show N LED drive settings as distinct lit phases (P0.18 high + P0.07 PWM), dark gaps between. Loops."""
import sys, time, os
from probe_host import Probe
P0 = 0x50000000
p = Probe(); o = p.o
dur = float(sys.argv[1])
PHASES = [(8000, 8000, "1 kHz 50%"), (80000, 80000, "100 Hz 50%"), (1600, 14400, "1 kHz 10% high"), (14400, 1600, "1 kHz 90% high")]
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
log = open("ledphases.log", "w", buffering=1)
def cnf(pin, v): o.wr(P0 + 0x700 + 4*pin, v)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for n, (hi, lo, name) in enumerate(PHASES, 1):
        if os.path.exists("/tmp/stopled"): break
        o.wr(P0 + 0x508, 1 << 18); cnf(18, 0x301)                 # enable
        log.write(f"{time.time():.1f} phase {n}: {name}\n")
        p.call(8, 1 << 7, hi, 5000, 0, lo, 0xC, timeout=15)       # 5 s of P0.07 PWM
        o.wr(P0 + 0x50C, 1 << 18)                                 # disable
        time.sleep(3.0)
    time.sleep(3.0)
cnf(18, 0x2); cnf(7, 0x2)
