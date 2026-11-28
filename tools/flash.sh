#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Usage: flash.sh <file.hex>   (run on the Pi) - stops the persistent OpenOCD server, flashes, restarts it.
HEX=$(readlink -f "$1")
cd "$(dirname "$0")"
touch /tmp/stoplog /tmp/stopmot /tmp/stopsq /tmp/stopled /tmp/stopmp   # stop helper loggers
[ -f /tmp/rttlog.pid ] && kill $(cat /tmp/rttlog.pid) 2>/dev/null; rm -f /tmp/rttlog.pid
sudo pkill -x openocd 2>/dev/null
for i in $(seq 40); do pgrep -x openocd >/dev/null || break; sleep 0.25; done
sudo pinctrl set 22 op dh
sudo openocd -f m240.cfg -f m240_procs.tcl -c "init" -c "m240_flash $HEX" -c "shutdown" 2>&1 \
  | grep -v -E "^(Info : (Listening|starting gdb)|For bug|Licensed|	http)"
./ocd_server.sh > /dev/null
