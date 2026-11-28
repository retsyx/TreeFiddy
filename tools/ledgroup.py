# SPDX-License-Identifier: GPL-3.0-only
"""Toggle pin group T (several frequencies) while holding group L low; loop. Usage: ledgroup.py <T> <L> <seconds>"""
import sys, time, os
from probe_host import Probe
T = [int(x) for x in sys.argv[1].split(",")]; L = [int(x) for x in sys.argv[2].split(",") if x]
dur = float(sys.argv[3])
tm = sum(1 << x for x in T); lm = sum(1 << x for x in L)
CFG = [(1, 4), (2.5, 2.5), (10, 40), (50, 50)]
p = Probe()
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for hi, lo in CFG:
        if os.path.exists("/tmp/stopled"): break
        p.call(8, tm, int(hi * 16), 1000, lm, int(lo * 16), 0x0, timeout=5)
    time.sleep(0.5)
