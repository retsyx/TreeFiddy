# SPDX-License-Identifier: GPL-3.0-only
"""LED hunt: drive partitions of the candidate pins high/low so that every ordered pair (X high, Y low)
occurs in at least one test (3 index bits x 2 polarities). Loops until /tmp/stopled exists."""
import time, os, sys
from ocd import OCD
P0 = 0x50000000
import json
PINS = json.loads(sys.argv[2]) if len(sys.argv) > 2 else [5, 6, 14, 15, 18, 28]
o = OCD()
def cnf(p, v): o.wr(P0 + 0x700 + 4*p, v)
def release():
    for p in PINS: cnf(p, 0x2)          # default: input, buffer disconnected
tests = []
nbits = max(1, (len(PINS) - 1).bit_length())
for k in range(nbits):
    for pol in (1, 0):
        hi = [p for i, p in enumerate(PINS) if ((i >> k) & 1) == pol]
        lo = [p for p in PINS if p not in hi]
        tests.append((hi, lo))
tests.append((list(PINS), []))   # all high
tests.append(([], list(PINS)))   # all low
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
log = open("ledpairs.log", "w", buffering=1)
t_end = time.time() + float(sys.argv[1])
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for n, (hi, lo) in enumerate(tests, 1):
        if os.path.exists("/tmp/stopled"): break
        o.wr(P0 + 0x508, sum(1 << p for p in hi)); o.wr(P0 + 0x50C, sum(1 << p for p in lo))
        for p in hi + lo: cnf(p, 0x1)
        log.write(f"{time.time():.1f} test {n}: high={hi} low={lo}\n")
        time.sleep(2.5)
        release()
        time.sleep(1.0)
release()
