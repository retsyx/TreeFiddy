# SPDX-License-Identifier: GPL-3.0-only
"""Leakage-drift test on all GPIOs + presence test for the 32 kHz (LFXO) and 32 MHz (HFXO) crystals."""
import time
from ocd import OCD
P0 = 0x50000000; IN = P0+0x510
def PIN_CNF(n): return P0 + 0x700 + 4*n
PINS = [0,1,2,3,4,5,6,7,8,14,15,16,17,18,20,28,29,30]
o = OCD(); o.cmd("halt")
def set_all(cnf, pins=PINS):
    for p in pins: o.wr(PIN_CNF(p), cnf)
def fmt(v): return " ".join(f"{p}:{(v>>p)&1}" for p in PINS)

for pre, name in ((0x4, "PD->float"), (0xC, "PU->float")):
    set_all(pre); time.sleep(0.05); set_all(0x0)
    t0 = time.time()
    for target in (0.0, 0.5, 3.0):
        while time.time() - t0 < target: time.sleep(0.01)
        print(f"{name:10s} t={target:3.1f}s  {fmt(o.rd(IN))}")
set_all(0xC)

CLK = 0x40000000
# --- LFXO ---
o.wr(CLK+0x00C, 1); time.sleep(0.02)          # TASKS_LFCLKSTOP
o.wr(CLK+0x104, 0)                            # EVENTS_LFCLKSTARTED = 0
o.wr(CLK+0x518, 1)                            # LFCLKSRC = Xtal
o.wr(CLK+0x008, 1)                            # TASKS_LFCLKSTART
t0 = time.time(); ev = 0
while time.time() - t0 < 2.0:
    ev = o.rd(CLK+0x104)
    if ev: break
    time.sleep(0.02)
print(f"LFXO: EVENTS_LFCLKSTARTED={ev} after {time.time()-t0:.2f}s, LFCLKSTAT=0x{o.rd(CLK+0x418):08x} (bit16=running, [1:0]=src 1=Xtal)")
o.wr(CLK+0x00C, 1)
# --- HFXO ---
o.wr(CLK+0x100, 0)
o.wr(CLK+0x000, 1)                            # TASKS_HFCLKSTART
t0 = time.time(); ev = 0
while time.time() - t0 < 1.0:
    ev = o.rd(CLK+0x100)
    if ev: break
    time.sleep(0.01)
print(f"HFXO: EVENTS_HFCLKSTARTED={ev} after {time.time()-t0:.2f}s, HFCLKSTAT=0x{o.rd(CLK+0x40C):08x} (0x10001 = xtal running)")
o.wr(CLK+0x004, 1)
# Regulators / power
POWER = 0x40000000
print(f"POWER.DCDCEN=0x{o.rd(POWER+0x578):x}  MAINREGSTATUS=0x{o.rd(POWER+0x640):x}  RESETREAS=0x{o.rd(POWER+0x400):x}")
print(f"USBREGSTATUS=0x{o.rd(POWER+0x438):x} (bit0 VBUS detected)")
