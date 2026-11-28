#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the Bluetooth tool treefiddy-config (host/) for Linux, Windows and macOS into host/build/.
# Needs Go 1.25 or later. The macOS binary uses CoreBluetooth through cgo, so it is only built on a Mac.
# Usage: scripts/build-tools.sh
. "$(dirname "$0")/common.sh"
command -v go > /dev/null || die "Go is not installed (https://go.dev/dl/)"
OUT="$ROOT/host/build"
mkdir -p "$OUT"
rm -f "$OUT"/treefiddy-update-*   # the tool's former name
cd "$ROOT/host" || exit 1
build() {   # build <os> <arch> <output name> [cgo]
  CGO_ENABLED=${4:-0} GOOS=$1 GOARCH=$2 go build -trimpath -ldflags="-s -w" -o "$OUT/$3" . \
    || die "building for $1/$2 failed"
}
for t in linux/amd64 linux/arm64 linux/arm; do
  build ${t%/*} ${t#*/} "treefiddy-config-linux-${t#*/}"
done
for a in amd64 arm64; do
  build windows $a "treefiddy-config-windows-$a.exe"
done
if [ "$(uname -s)" = Darwin ]; then
  build darwin arm64 mac-arm64.tmp 1 && build darwin amd64 mac-amd64.tmp 1
  lipo -create -output "$OUT/treefiddy-config-macos" "$OUT/mac-arm64.tmp" "$OUT/mac-amd64.tmp" \
    || die "lipo failed"
  rm -f "$OUT"/mac-*.tmp
else
  echo "(treefiddy-config-macos not built: it must be built on a Mac)"
fi
ls -1 "$OUT"
