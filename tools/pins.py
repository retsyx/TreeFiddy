# SPDX-License-Identifier: GPL-3.0-only
"""Direct GPIO control over SWD. Usage:
  pins.py out <0|1> <pin,pin,...>     drive pins as outputs
  pins.py in  <pu|pd|np> <pin,...>    make pins inputs with pull-up/down/none
  pins.py read                        print P0.IN"""
import sys
from ocd import OCD
P0 = 0x50000000
o = OCD()
cmd = sys.argv[1]
def plist(s): return [int(x) for x in s.split(",") if x != ""]
if cmd == "out":
    lvl, pins = int(sys.argv[2]), plist(sys.argv[3])
    mask = sum(1 << p for p in pins)
    o.wr(P0 + (0x508 if lvl else 0x50C), mask)   # OUTSET / OUTCLR first, then switch to output
    for p in pins: o.wr(P0 + 0x700 + 4*p, 0x1)
elif cmd == "in":
    cnf = {"pu": 0xC, "pd": 0x4, "np": 0x0}[sys.argv[2]]
    for p in plist(sys.argv[3]): o.wr(P0 + 0x700 + 4*p, cnf)
v = o.rd(P0 + 0x510)
print(f"IN=0x{v:08x}  " + " ".join(f"{p}:{v>>p&1}" for p in [0,1,2,3,4,5,6,7,8,14,15,16,17,18,20,28,29,30]))
