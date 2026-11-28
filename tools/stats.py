# SPDX-License-Identifier: GPL-3.0-only
"""Read the firmware's activity counters (m240_stats) over SWD and print rates.
Usage: stats.py <m240_stats addr hex> <seconds> [interval]"""
import sys, time
from ocd import OCD
NAMES = ["motion_irq", "motion_reads", "motion_empty", "wheel_irq", "wheel_polls",
         "button_irq", "reports", "idle_resets"]
o = OCD()
base, dur = int(sys.argv[1], 16), float(sys.argv[2])
step = float(sys.argv[3]) if len(sys.argv) > 3 else dur
def snap():
    v = o.rdn(base, 1 + len(NAMES))
    assert v[0] == 0x54415453, "m240_stats not found"
    return v[1:]
t0, s0 = time.time(), snap()
prev_t, prev = t0, s0
while time.time() - t0 < dur:
    time.sleep(step)
    t, s = time.time(), snap()
    d = [b - a for a, b in zip(prev, s)]
    line = "  ".join(f"{n}={x}" for n, x in zip(NAMES, d) if x)
    print(f"+{t - t0:5.1f}s  " + (line or "(no activity)"), flush=True)
    prev_t, prev = t, s
tot = [b - a for a, b in zip(s0, prev)]
el = prev_t - t0
print(f"TOTAL over {el:.0f}s: " + ", ".join(f"{n}={x} ({x/el:.2f}/s)" for n, x in zip(NAMES, tot)))
