#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Release the debugger without unplugging it: while a debugger holds the SWD port the nRF52 stays in its
# debug-interface mode (~1.8 mA instead of ~60 uA). scripts/flash.sh re-attaches it.
# Usage: scripts/detach.sh
. "$(dirname "$0")/common.sh"
pi '~/m240/swd_release.sh'
