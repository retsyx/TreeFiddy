#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Usage: flash.sh <file.hex>   (run on the Pi) - stops the persistent OpenOCD server, flashes, restarts it.
HEX=$(readlink -f "$1")
cd "$(dirname "$0")" && . ./ocd_common.sh
ocd_prepare
sudo openocd -f m240.cfg -f m240_procs.tcl -c "init" -c "m240_flash $HEX" -c "shutdown" 2>&1 \
  | grep -v -E "^(Info : (Listening|starting gdb)|For bug|Licensed|	http)"
./ocd_server.sh > /dev/null
