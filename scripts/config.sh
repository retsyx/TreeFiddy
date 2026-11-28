#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Run treefiddy-config, the Bluetooth tool for the mouse, built for this computer (host/build/; built
# first when missing or older than its sources, needs Go), or a release bundle's prebuilt one. The mouse
# must be paired and awake.
# Usage: scripts/config.sh -list                  settings with values, defaults, ranges, descriptions
#        scripts/config.sh -get [name ...]        settings as name=value lines (all without names)
#        scripts/config.sh -set name=value ...    change settings; "defaults" restores the defaults
#        scripts/config.sh -info                  firmware version
#        scripts/config.sh -h                     all options (firmware updates: scripts/update.sh)
. "$(dirname "$0")/common.sh"
case "$(uname -s)-$(uname -m)" in
  Darwin-*)                   NAME=treefiddy-config-macos ;;
  Linux-x86_64)               NAME=treefiddy-config-linux-amd64 ;;
  Linux-aarch64)              NAME=treefiddy-config-linux-arm64 ;;
  Linux-armv7l | Linux-armv6l) NAME=treefiddy-config-linux-arm ;;
  *) die "unsupported computer: run a treefiddy-config binary directly" ;;
esac
if [ -n "$BUNDLE" ]; then
  TOOL="$ROOT/$NAME"
  [ -f "$TOOL" ] || die "$TOOL not found"
  # Unpacking a downloaded bundle copies the download's quarantine to the tool, and macOS then blocks it.
  [ "$NAME" = treefiddy-config-macos ] && xattr -d com.apple.quarantine "$TOOL" 2>/dev/null
else
  TOOL="$ROOT/host/build/$NAME"
  [ -x "$TOOL" ] && [ -z "$(find "$ROOT/host" -newer "$TOOL" \( -name '*.go' -o -name 'go.*' \))" ] ||
    "$ROOT/scripts/build-tools.sh" "$NAME" > /dev/null || die "building treefiddy-config failed"
fi
exec "$TOOL" "$@"
