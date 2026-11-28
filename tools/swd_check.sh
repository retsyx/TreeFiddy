#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Check the SWD link (run on the Pi; called by scripts/setup-pi.sh): debug port ID, lock state, chip ID.
cd "$(dirname "$0")"
[ -f /tmp/rttlog.pid ] && kill $(cat /tmp/rttlog.pid) 2>/dev/null; rm -f /tmp/rttlog.pid
sudo pkill -x openocd 2>/dev/null
for i in $(seq 40); do pgrep -x openocd >/dev/null || break; sleep 0.25; done
sudo pinctrl set 22 op dh
sudo openocd -f m240.cfg -f m240_procs.tcl -c "init" -c "m240_check" -c "shutdown" 2>&1 \
  | grep -E "DPIDR|m240:|Error"
