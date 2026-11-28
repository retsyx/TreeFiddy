# SPDX-License-Identifier: GPL-3.0-only
"""Log sensor surface quality / shutter continuously. stop: touch /tmp/stopsq"""
import time, os, sys
from probe_host import Probe
p = Probe()
try: os.remove("/tmp/stopsq")
except FileNotFoundError: pass
out = open(sys.argv[1], "w"); t_end = time.time() + float(sys.argv[2])
X = Y = 0
def s12(v): return v - 4096 if v & 0x800 else v
while time.time() < t_end and not os.path.exists("/tmp/stopsq"):
    r = p.read(3, 2, 2, 7, ncs=20, half=16, trad=10)
    if r[0] & 0x80:
        X += s12(((r[3] >> 4) << 8) | r[1]); Y += s12(((r[3] & 0xF) << 8) | r[2])
    out.write(f"{time.time():.2f} squal={r[4]} shutter={r[5]<<8|r[6]} X={X} Y={Y}\n"); out.flush()
    time.sleep(0.05)
