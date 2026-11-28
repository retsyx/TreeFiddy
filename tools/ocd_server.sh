#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Start (or restart) a persistent OpenOCD server on the Pi: tcl 6666, telnet 4444, gdb 3333 (localhost only)
cd "$(dirname "$0")" && . ./ocd_common.sh
ocd_prepare
nohup sudo openocd -f m240.cfg -c "bindto 127.0.0.1" -c "init" > /tmp/openocd.log 2>&1 < /dev/null &
sleep 2
tail -3 /tmp/openocd.log
