# SPDX-License-Identifier: GPL-3.0-only
# Shared settings for the step scripts (sourced, not run).
# The Raspberry Pi that drives the SWD port; override with:  export M240_PI=user@host
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PI=${M240_PI:-pi@raspberrypi.local}
APP="$ROOT/firmware/m240"
BUILD="$APP/build"
# A release bundle (.github/workflows/release.yml) has no sources: its prebuilt firmware images and
# treefiddy-config binaries are in its top directory, next to scripts/.
BUNDLE=; [ -d "$APP" ] || BUNDLE=1
pi() { ssh -o ConnectTimeout=10 "$PI" "$@"; }
die() { echo "error: $*" >&2; exit 1; }
