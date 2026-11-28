# SPDX-License-Identifier: GPL-3.0-only
"""Correlate P0.07/P0.17 levels with the sensor Motion register. stop: touch /tmp/stopmp"""
import time, os, sys
from probe_host import Probe
P0 = 0x50000000
p = Probe()
for pin in (7, 17): p.o.wr(P0 + 0x700 + 4*pin, 0x0)    # input, no pull
try: os.remove("/tmp/stopmp")
except FileNotFoundError: pass
out = open(sys.argv[1], "w"); t_end = time.time() + float(sys.argv[2])
stats = {}
while time.time() < t_end and not os.path.exists("/tmp/stopmp"):
    b = p.o.rd(P0 + 0x510)
    r = p.read(3, 2, 2, 5, ncs=20, half=16, trad=10)
    a = p.o.rd(P0 + 0x510)
    key = (r[0] >> 7, b >> 17 & 1, a >> 17 & 1, b >> 7 & 1, a >> 7 & 1)
    stats[key] = stats.get(key, 0) + 1
    if r[0] & 0x80:
        out.write(f"{time.time():.2f} mot=1 P17 before={b>>17&1} after={a>>17&1}  P07 before={b>>7&1} after={a>>7&1} squal={r[4]}\n"); out.flush()
    time.sleep(0.02)
out.write("# (motion, P17 before, P17 after, P07 before, P07 after): count\n")
for k, v in sorted(stats.items()): out.write(f"# {k}: {v}\n")
