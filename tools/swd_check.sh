#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Check the SWD link (run on the Pi; called by scripts/setup-pi.sh): debug port ID, lock state, chip ID.
cd "$(dirname "$0")" && . ./ocd_common.sh
ocd_prepare
sudo openocd -f m240.cfg -f m240_procs.tcl -c "init" -c "m240_check" -c "shutdown" 2>&1 \
  | grep -E "DPIDR|m240:|Error"
