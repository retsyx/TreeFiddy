#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Follow the firmware's debug log (debug builds; captured on the Pi after scripts/flash.sh). Ctrl-C to stop.
# Usage: scripts/log.sh [lines]       lines  history to show first (default 40)
. "$(dirname "$0")/common.sh"
ssh -t "$PI" "tail -n ${1:-40} -f ~/m240/rtt.log | sed -u 's/\x1b\[[0-9;]*m//g'"
