# SPDX-License-Identifier: GPL-3.0-only
"""Minimal client for OpenOCD's TCL RPC port (default 6666)."""
import socket, time

class OCD:
    def __init__(self, host="127.0.0.1", port=6666, timeout=30):
        self.s = socket.create_connection((host, port), timeout=timeout)

    def cmd(self, c):
        self.s.sendall(c.encode() + b"\x1a")
        buf = b""
        while not buf.endswith(b"\x1a"):
            chunk = self.s.recv(65536)
            if not chunk:
                raise ConnectionError("openocd closed connection")
            buf += chunk
        return buf[:-1].decode(errors="replace").strip()

    def rd(self, addr):
        r = self.cmd(f"mrw 0x{addr:08x}")
        try:
            return int(r, 0)
        except ValueError:
            raise RuntimeError(f"read 0x{addr:08x} failed: {r!r}")

    def rdn(self, addr, n):
        r = self.cmd(f"read_memory 0x{addr:08x} 32 {n}")
        try:
            return [int(x, 0) for x in r.split()]
        except ValueError:
            raise RuntimeError(f"read_memory 0x{addr:08x} failed: {r!r}")

    def wr(self, addr, val):
        r = self.cmd(f"mww 0x{addr:08x} 0x{val & 0xffffffff:08x}")
        if r:
            raise RuntimeError(f"write 0x{addr:08x} failed: {r!r}")

    def wrn(self, addr, vals):
        r = self.cmd(f"write_memory 0x{addr:08x} 32 {{{' '.join(hex(v) for v in vals)}}}")
        if r:
            raise RuntimeError(f"write_memory failed: {r!r}")
