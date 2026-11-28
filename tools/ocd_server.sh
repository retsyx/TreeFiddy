#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Start (or restart) a persistent OpenOCD server on the Pi: tcl 6666, telnet 4444, gdb 3333 (localhost only)
sudo pkill -x openocd 2>/dev/null
for i in $(seq 40); do pgrep -x openocd >/dev/null || break; sleep 0.25; done
sudo pinctrl set 22 op dh
cd "$(dirname "$0")"
nohup sudo openocd -f m240.cfg -c "bindto 127.0.0.1" -c "init" > /tmp/openocd.log 2>&1 < /dev/null &
sleep 2
tail -3 /tmp/openocd.log
