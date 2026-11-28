# SPDX-License-Identifier: GPL-3.0-only
"""Host side of the probe-firmware mailbox (research/probe)."""
import time
from ocd import OCD
MB = 0x20004000
BUF = 0x20005000
class Probe:
    def __init__(self):
        self.o = OCD()
        assert self.o.rd(MB) == 0xB0B0CAFE, "probe firmware not running"
    def call(self, cmd, *args, timeout=10):
        a = list(args) + [0] * (12 - len(args))
        self.o.wrn(MB + 0x10, a)
        self.o.wr(MB + 4, cmd)
        t0 = time.time()
        while self.o.rd(MB + 4) != 0:
            if time.time() - t0 > timeout: raise TimeoutError(f"cmd {cmd}")
            time.sleep(0.005)
        return self.o.rdn(MB + 0x40, 48)
    def buf(self, n): 
        out = []
        for i in range(0, n, 256):
            out += self.o.rdn(BUF + 4*i, min(256, n - i))
        return out
    def read(self, sclk, sdio, addr, cnt=1, ncs=0xFF, half=0, trad=0):
        return self.call(2, sclk, sdio, ncs, addr, cnt, half, trad)[:cnt]
    def write(self, sclk, sdio, addr, val, ncs=0xFF):
        self.call(3, sclk, sdio, ncs, addr, val)

class Wave:
    """Build a step list for the probe's waveform engine (cmd 9)."""
    def __init__(self): self.steps = []
    def step(self, outset=0, outclr=0, dirset=0, dirclr=0, ticks=16):
        self.steps.append((outset, outclr, dirset, dirclr, ticks)); return len(self.steps) - 1
def run_wave(p, w):
    flat = [x for s in w.steps for x in s]
    for i in range(0, len(flat), 200):
        p.o.wrn(BUF + 4*i, flat[i:i+200])
    n = p.call(9, len(w.steps))[0]
    return p.o.rdn(BUF + 4*2048, n) if n <= 256 else p.o.rdn(BUF + 4*2048, 256) + p.o.rdn(BUF + 4*(2048+256), n - 256)
