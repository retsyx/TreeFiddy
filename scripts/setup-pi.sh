#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Step 2: prepare the Raspberry Pi - copy the SWD helpers to ~/m240, install OpenOCD if missing,
# and check that the mouse's debug port answers.
# Usage: scripts/setup-pi.sh
. "$(dirname "$0")/common.sh"
pi true || die "cannot ssh to $PI (set M240_PI=user@host)"
pi 'mkdir -p ~/m240'
scp -q "$ROOT"/tools/*.sh "$ROOT"/tools/*.py "$ROOT"/tools/*.cfg "$ROOT"/tools/*.tcl "$PI":m240/ || die "copy failed"
pi 'command -v openocd >/dev/null || (sudo apt-get update && sudo apt-get install -y openocd)' || die "OpenOCD install failed"
pi 'openocd --version 2>&1 | head -1'
echo "Checking the SWD link (expect 'SWD DPIDR 0x2ba01477')..."
pi '~/m240/swd_check.sh'
