# SPDX-License-Identifier: GPL-3.0-only
"""Attach OpenOCD's RTT reader to a running image. Usage: rtt_start.py <_SEGGER_RTT address hex>"""
import sys
from ocd import OCD
addr = sys.argv[1]
o = OCD()
o.cmd("rtt stop")
o.cmd("rtt server stop 9090")
print(o.cmd(f'rtt setup 0x{addr} 0x30 "SEGGER RTT"'))
print(o.cmd("rtt polling_interval 20"))
r = o.cmd("rtt start"); print(r)
print(o.cmd("rtt server start 9090 0"))
