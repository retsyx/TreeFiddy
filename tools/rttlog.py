# SPDX-License-Identifier: GPL-3.0-only
"""Stream RTT channel 0 from OpenOCD's RTT server (port 9090) into a log file with timestamps."""
import socket, sys, time, os
open("/tmp/rttlog.pid", "w").write(str(os.getpid()))
out = open(sys.argv[1], "a", buffering=1)
while True:
    try:
        s = socket.create_connection(("127.0.0.1", 9090), timeout=5)
        s.settimeout(None)
        buf = b""
        while True:
            d = s.recv(4096)
            if not d: break
            buf += d
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                out.write(f"{time.strftime('%H:%M:%S')} {line.decode(errors='replace').rstrip()}\n")
    except Exception as e:
        out.write(f"# rtt reconnect ({e})\n"); time.sleep(1)
