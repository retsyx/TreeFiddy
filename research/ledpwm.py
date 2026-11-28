# SPDX-License-Identifier: GPL-3.0-only
"""LED hunt with the probe firmware: PWM one pin while holding others low.
Usage: ledpwm.py <secs> <pwm_pin> <low_pins comma list or -> [hold_ms]"""
import sys, time, os
from probe_host import Probe
p = Probe()
dur, pin = float(sys.argv[1]), int(sys.argv[2])
low = [int(x) for x in sys.argv[3].split(",")] if len(sys.argv) > 3 and sys.argv[3] != "-" else []
hold = int(sys.argv[4]) if len(sys.argv) > 4 else 1500
lowmask = sum(1 << x for x in low)
CFG = [(80, 80), (160, 160), (400, 400), (800, 800), (1600, 1600), (8000, 8000), (32, 128), (160, 640), (640, 160)]
try: os.remove("/tmp/stopled")
except FileNotFoundError: pass
log = open("ledpwm.log", "w", buffering=1)
t_end = time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stopled"):
    for hi, lo in CFG:
        if os.path.exists("/tmp/stopled"): break
        f = 16e6 / (hi + lo)
        log.write(f"{time.time():.1f} pin {pin} {f/1000:.1f} kHz duty {100*hi/(hi+lo):.0f}% low={low}\n")
        p.call(8, 1 << pin, hi, hold, lowmask, lo, 0x2, timeout=10)
    time.sleep(1.5)
