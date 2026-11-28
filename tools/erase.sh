#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Mass-erase + unlock the nRF52820 (run on the Pi; called by scripts/erase.sh). Destroys all flash and UICR.
cd "$(dirname "$0")" && . ./ocd_common.sh
ocd_prepare
sudo openocd -f m240.cfg -f m240_procs.tcl -c "init" -c "m240_erase" -c "nrf52.dap dpreg 4 0" -c "shutdown" 2>&1 \
  | grep -E "DPIDR|m240:|Error"
