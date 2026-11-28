# SPDX-License-Identifier: GPL-3.0-only
"""Hold each remaining suspect pin high, then low, 3 s each, in a loop (P0.07, P0.04)."""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
log = open("ledlast.log", "w", buffering=1)
t_end = time.time() + float(sys.argv[1])
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for pin in (7, 4):
        for lvl in (1, 0):
            if os.path.exists("/tmp/stopled"): break
            o.wr(P0 + (0x508 if lvl else 0x50C), 1 << pin); cnf(pin, 0x1)
            log.write(f"{time.time():.1f} P0.{pin:02d} driven {lvl}\n")
            time.sleep(3.0)
            cnf(pin, 0x2)
            time.sleep(1.0)
for pin in (7, 4): cnf(pin, 0x2)
