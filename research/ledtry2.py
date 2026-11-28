# SPDX-License-Identifier: GPL-3.0-only
"""Hold a set of pins at fixed levels, cycle P0.18 low/high.
Usage: ledtry2.py <secs> <low_s> <high_s> <pin=level,...>   level: 1, 0, pu, pd, float"""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
dur, low_s, high_s = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3])
held = []
for item in (sys.argv[4].split(",") if len(sys.argv) > 4 and sys.argv[4] else []):
    p, lvl = item.split("="); p = int(p); held.append(p)
    if lvl == "1": o.wr(P0 + 0x508, 1 << p); cnf(p, 0x301)
    elif lvl == "0": o.wr(P0 + 0x50C, 1 << p); cnf(p, 0x301)
    elif lvl == "pu": cnf(p, 0xC)
    elif lvl == "pd": cnf(p, 0x4)
    else: cnf(p, 0x2)
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    o.wr(P0 + 0x50C, 1 << 18); time.sleep(low_s)
    o.wr(P0 + 0x508, 1 << 18); time.sleep(high_s)
for p in held + [18]: cnf(p, 0x2)
