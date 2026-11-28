#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Update the mouse over Bluetooth (treefiddy-config -update) with the last release build
# (scripts/build.sh --release). The mouse must be paired with this computer and awake.
# Usage: scripts/update.sh [-recover] [options] [firmware.bin]
#   firmware.bin  default: the newest firmware/m240/build/treefiddy-<version>.bin
#   -recover      the mouse is already in update mode (no working firmware)
#   options       -id, -address, -force: see scripts/config.sh -h
. "$(dirname "$0")/common.sh"
case " $* " in
  *" -recover "*) ;;
  *) set -- -update "$@" ;;
esac
case " $* " in
  *.bin\ * | *" -h "*) ;;
  *) BIN=$(ls -t "$BUILD"/treefiddy-*.bin 2>/dev/null | head -1)
     [ -n "$BIN" ] || die "no firmware file: run scripts/build.sh --release, or name a .bin"
     set -- "$@" "$BIN" ;;
esac
exec "$ROOT/scripts/config.sh" "$@"
