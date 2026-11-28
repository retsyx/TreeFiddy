# SPDX-License-Identifier: GPL-3.0-only
"""LED test: repeat [P0.07 low arm_s] -> [P0.07 <after>] -> [P0.18 high high_s] -> [P0.18 low].
Usage: ledarm.py <secs> <arm_s> <high_s> <after: pu|1|float>"""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
dur, arm_s, high_s, after = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    o.wr(P0 + 0x50C, 1 << 18)
    o.wr(P0 + 0x50C, 1 << 7); cnf(7, 0x1); time.sleep(arm_s)
    if after == "pu": cnf(7, 0xC)
    elif after == "1": o.wr(P0 + 0x508, 1 << 7); cnf(7, 0x301)
    else: cnf(7, 0x2)
    time.sleep(0.05)
    o.wr(P0 + 0x508, 1 << 18); time.sleep(high_s)
cnf(7, 0x2); cnf(18, 0x2)
