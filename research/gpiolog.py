# SPDX-License-Identifier: GPL-3.0-only
"""Poll P0.IN over SWD and log every change with a timestamp.
Usage: gpiolog.py <seconds> <outfile> [pincnf_hex]   (stop early: touch /tmp/stoplog)"""
import time, sys, os
from ocd import OCD
P0 = 0x50000000
PINS = [0,1,2,3,4,5,6,7,8,14,15,16,17,18,20,28,29,30]
dur, outfn = float(sys.argv[1]), sys.argv[2]
cnf = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0xC
o = OCD()
def setup():
    for p in PINS: o.wr(P0 + 0x700 + 4*p, cnf)
setup()
try: os.remove("/tmp/stoplog")
except FileNotFoundError: pass
out = open(outfn, "w")
last, n, t_end = None, 0, time.time() + dur
while time.time() < t_end and not os.path.exists("/tmp/stoplog"):
    try:
        v = o.rd(P0 + 0x510); n += 1
        if (o.rd(P0 + 0x700 + 4*2) if n % 500 == 0 else cnf) != cnf:   # chip reset? re-apply config
            out.write(f"{time.time():.4f} RECONFIG\n"); setup()
    except Exception as e:
        out.write(f"{time.time():.4f} ERR {e}\n"); out.flush(); time.sleep(0.2); last = None
        continue
    if v != last:
        out.write(f"{time.time():.4f} {v:08x}\n"); out.flush(); last = v
out.write(f"# reads={n} rate={n/dur:.0f}/s\n"); out.close()
