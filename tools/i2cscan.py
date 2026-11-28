# SPDX-License-Identifier: GPL-3.0-only
"""Bit-banged I2C address scan on two pins via the probe firmware waveform engine (open-drain emulation:
OUT=0, DIRSET = drive low, DIRCLR = release to the internal pull-up). Usage: i2cscan.py <scl> <sda>"""
import sys
from probe_host import Probe, Wave, run_wave
P0 = 0x50000000
scl, sda = int(sys.argv[1]), int(sys.argv[2])
p = Probe(); o = p.o
for pin in (scl, sda):
    o.wr(P0 + 0x50C, 1 << pin)            # OUT = 0
    o.wr(P0 + 0x700 + 4*pin, 0xC)         # input, buffer on, pull-up (DIR toggled by the wave)
T = 80                                     # 5 us per phase (~100 kHz)
L = lambda m: dict(dirset=m)               # drive low
H = lambda m: dict(dirclr=m)               # release high
S, D = 1 << scl, 1 << sda
def add_byte(w, b, sample_idx):
    for i in range(7, -1, -1):
        w.step(**(L(D) if not (b >> i) & 1 else H(D)), ticks=T)   # set SDA while SCL low
        w.step(**H(S), ticks=T)                                    # SCL high
        w.step(**L(S), ticks=T)                                    # SCL low
    w.step(**H(D), ticks=T)                                        # release SDA for ACK
    sample_idx.append(w.step(**H(S), ticks=T))                     # SCL high: sample ACK here
    w.step(**L(S), ticks=T)
found = []
addrs = list(range(0x03, 0x78))
for c in range(0, len(addrs), 9):
    w = Wave(); idx = []
    for a in addrs[c:c+9]:
        w.step(**H(D), ticks=T); w.step(**H(S), ticks=T)          # idle high
        w.step(**L(D), ticks=T)                                    # START: SDA low while SCL high
        w.step(**L(S), ticks=T)
        add_byte(w, (a << 1) | 0, idx)                             # address + write
        w.step(**L(D), ticks=T); w.step(**H(S), ticks=T); w.step(**H(D), ticks=T)   # STOP
    r = run_wave(p, w)
    for a, i in zip(addrs[c:c+9], idx):
        if not (r[i] >> sda) & 1: found.append(hex(a))
print(f"SCL=P0.{scl:02d} SDA=P0.{sda:02d}: ACKing addresses: {found if found else 'none'}")
for pin in (scl, sda): o.wr(P0 + 0x518 + 4, 1 << pin); o.wr(P0 + 0x700 + 4*pin, 0x2)
