# SPDX-License-Identifier: GPL-3.0-only
"""Repeat: P0.18 low <low_s>, high <high_s> (other pins untouched). Usage: p18blink.py <secs> [low_s high_s]"""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
dur = float(sys.argv[1]); low_s = float(sys.argv[2]) if len(sys.argv) > 2 else 2.0
high_s = float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
o.wr(P0 + 0x50C, 1 << 18); o.wr(P0 + 0x700 + 4*18, 0x1)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    o.wr(P0 + 0x50C, 1 << 18); time.sleep(low_s)
    o.wr(P0 + 0x508, 1 << 18); time.sleep(high_s)
o.wr(P0 + 0x700 + 4*18, 0x2)
