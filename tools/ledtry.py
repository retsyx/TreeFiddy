# SPDX-License-Identifier: GPL-3.0-only
"""Hold P0.07 at a level/drive, cycle P0.18 low/high. Usage: ledtry.py <secs> <p07: 1|0|pu|float> <low_s> <high_s>"""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
dur, mode, low_s, high_s = float(sys.argv[1]), sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
if mode == "1": o.wr(P0 + 0x508, 1 << 7); cnf(7, 0x301)      # high, high-drive
elif mode == "0": o.wr(P0 + 0x50C, 1 << 7); cnf(7, 0x301)    # low, high-drive
elif mode == "pu": cnf(7, 0xC)
else: cnf(7, 0x2)
o.wr(P0 + 0x50C, 1 << 18); cnf(18, 0x1)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    o.wr(P0 + 0x50C, 1 << 18); time.sleep(low_s)
    o.wr(P0 + 0x508, 1 << 18); time.sleep(high_s)
cnf(18, 0x2); cnf(7, 0x2)
