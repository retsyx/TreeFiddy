# SPDX-License-Identifier: GPL-3.0-only
"""Classify nRF52820 GPIOs by reading them with internal pull-up vs pull-down (no firmware needed)."""
import sys, time
from ocd import OCD

P0 = 0x50000000
OUT, OUTSET, OUTCLR, IN, DIR = P0+0x504, P0+0x508, P0+0x50C, P0+0x510, P0+0x514
def PIN_CNF(n): return P0 + 0x700 + 4*n
PINS = [0,1,2,3,4,5,6,7,8,14,15,16,17,18,20,28,29,30]
CNF_IN_NOPULL, CNF_IN_PD, CNF_IN_PU = 0x0, 0x4, 0xC

o = OCD()
print("halt:", o.cmd("halt") or "ok")
print("FICR 0x130/0x134 (errata var1/var2):", [hex(x) for x in o.rdn(0x10000130, 2)])
print("FICR INFO.PART..FLASH:", [hex(x) for x in o.rdn(0x10000100, 5)])
print("UICR.PSELRESET:", [hex(x) for x in o.rdn(0x10001200, 2)])

def set_all(cnf):
    for p in PINS: o.wr(PIN_CNF(p), cnf)
    time.sleep(0.05)
    return o.rd(IN)

t0 = time.time(); o.rd(IN); n = 50
for _ in range(n): o.rd(IN)
print(f"read rate: {n/(time.time()-t0):.0f} reads/s")

res = {}
for name, cnf in (("PU", CNF_IN_PU), ("PD", CNF_IN_PD), ("NP", CNF_IN_NOPULL)):
    res[name] = set_all(cnf)
    print(f"{name}: IN=0x{res[name]:08x}")
set_all(CNF_IN_PU)

print("\npin  PU PD NP  class")
for p in PINS:
    b = lambda k: (res[k] >> p) & 1
    pu, pd, np_ = b("PU"), b("PD"), b("NP")
    if pu == 1 and pd == 0: cls = "follows pull (floating / weak / open)"
    elif pu == 1 and pd == 1: cls = "DRIVEN HIGH externally"
    elif pu == 0 and pd == 0: cls = "DRIVEN LOW externally"
    else: cls = "??? (inverted)"
    print(f"P0.{p:02d}  {pu}  {pd}  {np_}  {cls}")
