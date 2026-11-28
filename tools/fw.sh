#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Developer shortcut: build + flash (+ debug log capture on the Pi).
# Usage: tools/fw.sh [--no-build] [--release] [-- <extra CMake args>]   (options as scripts/build.sh)
D=$(cd "$(dirname "$0")/.." && pwd)
if [ "$1" = "--no-build" ]; then shift; exec "$D/scripts/flash.sh"; fi
"$D/scripts/build.sh" "$@" && exec "$D/scripts/flash.sh"
