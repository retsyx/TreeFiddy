# SPDX-License-Identifier: GPL-3.0-only
"""Read optical-sensor registers 0x00-0x1F through the probe firmware at several bit timings (SCLK half-period,
turnaround delay) to find settings that read back consistently.
Usage: rd.py <sclk> <sdio> [ncs]   (P0 pin numbers; without ncs = 2-wire)"""
import sys
from probe_host import Probe
p = Probe()
sclk, sdio = int(sys.argv[1]), int(sys.argv[2])
ncs = int(sys.argv[3]) if len(sys.argv) > 3 else 0xFF
for half, trad in ((16, 5), (16, 50), (64, 100), (8, 5)):
    p.call(6, sclk, 10, 2000)   # resync
    r = p.read(sclk, sdio, 0, 32, ncs=ncs, half=half, trad=trad)
    print(f"half={half:3d} trad={trad:3d}us regs 0x00-0x1f:", " ".join(f"{x:02x}" for x in r))
