# SPDX-License-Identifier: GPL-3.0-only
"""Dump optical-sensor registers 0x00-0x7F over 3-wire SPI (NCS=P0.20, SCLK=P0.03, SDIO=P0.02) via the probe
firmware, twice, and list the registers that changed between the two reads."""
from probe_host import Probe
p = Probe()
NCS, SCLK, SDIO = 20, 3, 2
regs = []
for base in range(0, 0x80, 32):
    regs += p.read(SCLK, SDIO, base, 32, ncs=NCS, half=16, trad=10)
for row in range(0, 0x80, 16):
    print(f"{row:02x}: " + " ".join(f"{regs[row+i]:02x}" for i in range(16)))
regs2 = []
for base in range(0, 0x80, 32):
    regs2 += p.read(SCLK, SDIO, base, 32, ncs=NCS, half=16, trad=10)
print("changed on 2nd read:", " ".join(f"{i:02x}:{regs[i]:02x}->{regs2[i]:02x}" for i in range(0x80) if regs[i] != regs2[i]))
