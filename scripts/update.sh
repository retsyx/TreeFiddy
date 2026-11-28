#!/bin/sh
# Update the mouse over Bluetooth with the last release build (scripts/build.sh --release). The mouse
# must be paired with this computer and awake. Builds the update tool first if needed (needs Go).
# Usage: scripts/update.sh [options] [firmware.bin]     options: see host/build/treefiddy-update -h
#   firmware.bin  default: the newest firmware/m240/build/treefiddy-<version>.bin
#   -info         only show the mouse's firmware version
#   -recover      the mouse is already in update mode (no working firmware)
#   -config       show or change the mouse's settings (scripts/config.sh)
. "$(dirname "$0")/common.sh"
case "$(uname -s)-$(uname -m)" in
  Darwin-*)                   TOOL=treefiddy-update-macos ;;
  Linux-x86_64)               TOOL=treefiddy-update-linux-amd64 ;;
  Linux-aarch64)              TOOL=treefiddy-update-linux-arm64 ;;
  Linux-armv7l | Linux-armv6l) TOOL=treefiddy-update-linux-arm ;;
  *) die "unsupported computer: run a tool from host/build directly" ;;
esac
TOOL="$ROOT/host/build/$TOOL"
# (Re)build when missing or older than its sources
[ -x "$TOOL" ] && [ -z "$(find "$ROOT/host" -newer "$TOOL" \( -name '*.go' -o -name 'go.*' \))" ] ||
  "$ROOT/scripts/build-tools.sh" > /dev/null || die "building the update tool failed"
case " $* " in
  *.bin\ * | *" -info "* | *" -config "* | *" -h "*) ;;
  *) set -- "$@" $(ls -t "$BUILD"/treefiddy-*.bin 2>/dev/null | head -1) ;;
esac
exec "$TOOL" "$@"
