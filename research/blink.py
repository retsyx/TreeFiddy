# SPDX-License-Identifier: GPL-3.0-only
"""Blink pins by driving them to <level> for 1.5 s then releasing (input, no pull) for 1 s. Usage: blink.py <pins> <level> <seconds>"""
import sys, time, os
from ocd import OCD
P0 = 0x50000000
pins = [int(x) for x in sys.argv[1].split(",")]; lvl = int(sys.argv[2]); dur = float(sys.argv[3])
mask = sum(1 << x for x in pins)
o = OCD()
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    o.wr(P0 + (0x508 if lvl else 0x50C), mask)
    for p in pins: o.wr(P0 + 0x700 + 4*p, 0x1)          # output, input buffer connected
    v = o.rd(P0 + 0x510)
    print(f"{time.time():.2f} driven {lvl}: IN bits " + " ".join(f"{p}:{v>>p&1}" for p in pins), flush=True)
    time.sleep(1.5)
    for p in pins: o.wr(P0 + 0x700 + 4*p, 0x0)          # input, no pull
    v = o.rd(P0 + 0x510)
    print(f"{time.time():.2f} released: IN bits " + " ".join(f"{p}:{v>>p&1}" for p in pins), flush=True)
    time.sleep(1.0)
