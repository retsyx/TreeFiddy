# SPDX-License-Identifier: GPL-3.0-only
"""Poll sensor motion registers (PMW3610-style 0x02..0x05) and log accumulated X/Y. stop: touch /tmp/stopmot"""
import time, os, sys
from probe_host import Probe
NCS, SCLK, SDIO = 20, 3, 2
p = Probe()
try: os.remove("/tmp/stopmot")
except FileNotFoundError: pass
out = open(sys.argv[1], "w")
X = Y = 0; n = 0; t_end = time.time() + float(sys.argv[2])
def s12(v): return v - 4096 if v & 0x800 else v
while time.time() < t_end and not os.path.exists("/tmp/stopmot"):
    r = p.read(SCLK, SDIO, 2, 4, ncs=NCS, half=16, trad=10)
    n += 1
    mot, xl, yl, xyh = r
    if mot & 0x80:
        dx = s12(((xyh >> 4) << 8) | xl); dy = s12(((xyh & 0xF) << 8) | yl)
        X += dx; Y += dy
        out.write(f"{time.time():.3f} mot={mot:02x} dx={dx} dy={dy} X={X} Y={Y}\n"); out.flush()
out.write(f"# polls={n}\n")
