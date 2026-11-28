#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the Bluetooth tool treefiddy-config (host/) into host/build/: for Linux, Windows and macOS, or
# only the named binaries (scripts/config.sh builds just this computer's). Needs Go 1.25 or later. The
# macOS binary uses CoreBluetooth through cgo, so it is only built on a Mac.
# Usage: scripts/build-tools.sh [treefiddy-config-<os>-<arch>[.exe] | treefiddy-config-macos ...]
. "$(dirname "$0")/common.sh"
command -v go > /dev/null || die "Go is not installed (https://go.dev/dl/)"
OUT="$ROOT/host/build"
mkdir -p "$OUT"
cd "$ROOT/host" || exit 1
build() {   # build <os> <arch> <output name> [cgo]
  CGO_ENABLED=${4:-0} GOOS=$1 GOARCH=$2 go build -trimpath -ldflags="-s -w" -o "$OUT/$3" . \
    || die "building for $1/$2 failed"
}
TOOLS="treefiddy-config-linux-amd64 treefiddy-config-linux-arm64 treefiddy-config-linux-arm
  treefiddy-config-windows-amd64.exe treefiddy-config-windows-arm64.exe treefiddy-config-macos"
[ $# -gt 0 ] && TOOLS="$*"
for t in $TOOLS; do
  case "$t" in
    treefiddy-config-linux-*) build linux "${t#treefiddy-config-linux-}" "$t" ;;
    treefiddy-config-windows-*.exe) a=${t#treefiddy-config-windows-}; build windows "${a%.exe}" "$t" ;;
    treefiddy-config-macos)
      if [ "$(uname -s)" = Darwin ]; then   # universal binary
        build darwin arm64 mac-arm64.tmp 1 && build darwin amd64 mac-amd64.tmp 1
        lipo -create -output "$OUT/$t" "$OUT/mac-arm64.tmp" "$OUT/mac-amd64.tmp" || die "lipo failed"
        rm -f "$OUT"/mac-*.tmp
      else
        echo "($t not built: it must be built on a Mac)"
      fi ;;
    *) die "unknown tool: $t" ;;
  esac
done
ls -1 "$OUT"
