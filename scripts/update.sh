#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Update the mouse over Bluetooth (treefiddy-config -update) with the last release build
# (scripts/build.sh --release), or a release bundle's firmware. The mouse must be paired with this
# computer and awake.
# Usage: scripts/update.sh [-recover] [options] [firmware.bin]
#   firmware.bin  default: the newest firmware/m240/build/treefiddy-<version>.bin; in a release bundle,
#                 its treefiddy-<version>-ble-update.bin
#   -recover      the mouse is already in update mode (no working firmware)
#   options       -id, -address, -force: see scripts/config.sh -h
. "$(dirname "$0")/common.sh"
case " $* " in
  *" -recover "*) ;;
  *) set -- -update "$@" ;;
esac
case " $* " in
  *.bin\ * | *" -h "*) ;;
  *) if [ -n "$BUNDLE" ]; then BIN=$(ls "$ROOT"/treefiddy-*-ble-update.bin 2>/dev/null | tail -1)
     else BIN=$(ls -t "$BUILD"/treefiddy-*.bin 2>/dev/null | head -1); fi
     [ -n "$BIN" ] || die "no firmware file: run scripts/build.sh --release, or name a .bin"
     set -- "$@" "$BIN" ;;
esac
exec "$ROOT/scripts/config.sh" "$@"
