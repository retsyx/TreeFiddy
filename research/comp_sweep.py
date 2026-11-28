# SPDX-License-Identifier: GPL-3.0-only
"""Measure analog pin voltages with the nRF52820 COMP by sweeping the single-ended threshold."""
import sys, time
from ocd import OCD
COMP = 0x40013000
o = OCD()
def measure(ain, refsel, vref):
    o.wr(COMP + 0x500, 0)            # disable
    o.wr(COMP + 0x504, ain)          # PSEL
    o.wr(COMP + 0x508, refsel)       # REFSEL
    o.wr(COMP + 0x534, 0)            # MODE: single-ended, low-power
    o.wr(COMP + 0x538, 0)            # no hysteresis
    o.wr(COMP + 0x500, 2)            # enable
    res = []
    for n in range(64):
        o.wr(COMP + 0x530, (n << 8) | n)   # THUP = THDOWN = n
        o.wr(COMP + 0x100, 0)
        o.wr(COMP + 0x000, 1)              # START
        time.sleep(0.002)
        o.wr(COMP + 0x008, 1)              # SAMPLE
        res.append(o.rd(COMP + 0x400) & 1)
        o.wr(COMP + 0x004, 1)              # STOP
    o.wr(COMP + 0x500, 0)
    # RESULT=1 while input above threshold; find first n where it drops to 0
    cross = next((n for n, r in enumerate(res) if r == 0), 64)
    v = cross / 64 * vref
    return v, "".join(map(str, res))
P0 = 0x50000000
for pin in (2, 3, 4, 5): o.wr(P0 + 0x700 + 4*pin, 0x2)   # disconnect input buffers (analog use)
for ain, pin in ((0, 2), (1, 3), (2, 4), (3, 5)):
    v18, bits18 = measure(ain, 1, 1.8)     # internal 1.8 V reference
    vdd, bitsdd = measure(ain, 4, 2.0)     # VDD reference (nominal 2.0 V)
    print(f"AIN{ain} (P0.{pin:02d}): ~{v18:.2f} V vs 1V8-ref   ~{vdd:.2f} V vs VDD(2.0)-ref   [{bits18}]")
# wheel pull-up check: P0.08 / P0.29 input, no pull
for pin in (8, 29): o.wr(P0 + 0x700 + 4*pin, 0x0)
time.sleep(0.01)
v = o.rd(P0 + 0x510)
print(f"wheel pins with NO internal pull: P0.08={v>>8&1} P0.29={v>>29&1}")
for pin in (8, 29): o.wr(P0 + 0x700 + 4*pin, 0x4)
time.sleep(0.01)
v = o.rd(P0 + 0x510)
print(f"wheel pins with internal PULL-DOWN: P0.08={v>>8&1} P0.29={v>>29&1}")
for pin in (8, 29): o.wr(P0 + 0x700 + 4*pin, 0x0)
