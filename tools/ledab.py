# SPDX-License-Identifier: GPL-3.0-only
"""Set the firmware's LED brightness A/B test waveforms over SWD.
Usage: ledab.py <led_ab addr hex> <A_hz> <A_duty%> <B_hz> <B_duty%> [on_ms gap_ms long_gap_ms]
       ledab.py <addr> off        (disable the test; normal LED patterns resume)"""
import sys
from ocd import OCD
o = OCD()
base = int(sys.argv[1], 16)
assert o.rd(base) == 0x4C454441, "led_ab struct not found (is CONFIG_M240_LED_AB_TEST on?)"
if sys.argv[2] == "off":
    o.wr(base + 4, 0); print("A/B test disabled"); sys.exit()
def wave(hz, duty):
    period = round(1e6 / float(hz)); pulse = round(period * float(duty) / 100)
    return period, max(1, min(period - 1, pulse))
ap, aw = wave(sys.argv[2], sys.argv[3]); bp, bw = wave(sys.argv[4], sys.argv[5])
vals = [1, ap, aw, bp, bw]
if len(sys.argv) > 8: vals += [int(sys.argv[6]), int(sys.argv[7]), int(sys.argv[8])]
o.wrn(base + 4, vals)
r = o.rdn(base, 10)
print(f"A: period {r[2]} us, high {r[3]} us | B: period {r[4]} us, high {r[5]} us | on {r[6]} ms, gap {r[7]} ms, long gap {r[8]} ms | cycles so far {r[9]}")
