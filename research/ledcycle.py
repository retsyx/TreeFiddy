# SPDX-License-Identifier: GPL-3.0-only
"""Cycle square waves on given pins so a human can watch the LED. Usage: ledcycle.py <pins> <seconds>
Each cycle: a sweep of (high_us, low_us) configs, 1.5 s each, 0.4 s gap. stop: touch /tmp/stopled"""
import sys, time, os
from probe_host import Probe
pins = [int(x) for x in sys.argv[1].split(",")]
dur = float(sys.argv[2])
mask = sum(1 << x for x in pins)
CFG = [(0.5, 4.5), (1, 4), (2.5, 2.5), (5, 5), (10, 40), (50, 50), (250, 250)]   # us high, us low
p = Probe()
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for hi, lo in CFG:
        if os.path.exists("/tmp/stopled"): break
        print(f"{time.time():.2f} square hi={hi}us lo={lo}us", flush=True)
        p.call(8, mask, int(hi * 16), 1500, 0, int(lo * 16), 0x0, timeout=5)
        time.sleep(0.4)
