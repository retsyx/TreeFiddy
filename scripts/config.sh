#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Run treefiddy-config, the Bluetooth tool for the mouse, built for this computer (host/build/; built
# first when missing or older than its sources, needs Go). The mouse must be paired and awake.
# Usage: scripts/config.sh -list                  settings with values, defaults, ranges, descriptions
#        scripts/config.sh -get [name ...]        settings as name=value lines (all without names)
#        scripts/config.sh -set name=value ...    change settings; "defaults" restores the defaults
#        scripts/config.sh -info                  firmware version
#        scripts/config.sh -set-password          set or change the mouse's password (-remove-password)
#        scripts/config.sh -h                     all options (firmware updates: scripts/update.sh)
. "$(dirname "$0")/common.sh"
case "$(uname -s)-$(uname -m)" in
  Darwin-*)                   NAME=treefiddy-config-macos ;;
  Linux-x86_64)               NAME=treefiddy-config-linux-amd64 ;;
  Linux-aarch64)              NAME=treefiddy-config-linux-arm64 ;;
  Linux-armv7l | Linux-armv6l) NAME=treefiddy-config-linux-arm ;;
  *) die "unsupported computer: run a tool from host/build directly" ;;
esac
TOOL="$ROOT/host/build/$NAME"
[ -x "$TOOL" ] && [ -z "$(find "$ROOT/host" -newer "$TOOL" \( -name '*.go' -o -name 'go.*' \))" ] ||
  "$ROOT/scripts/build-tools.sh" "$NAME" > /dev/null || die "building treefiddy-config failed"
exec "$TOOL" "$@"
