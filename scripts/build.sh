#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Step 4: build the firmware (always a clean build). Settings come from firmware/m240/mouse.conf.
# Usage: scripts/build.sh [--release] [-- <extra CMake/Kconfig args, e.g. -DCONFIG_M240_IDLE_SLEEP_S=60>]
#   (default)  debug build: logging over RTT, standalone image (no bootloader, no Bluetooth updates)
#   --release  release build: no logging; MCUboot + Bluetooth updater + mouse firmware
#              -> build/merged.hex (flash over SWD) and build/treefiddy-<version>.bin (Bluetooth update)
. "$(dirname "$0")/common.sh"
. "$ROOT/tools/ncs-env.sh" || exit 1
REL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --release) REL=1; shift ;;
    --) shift; break ;;
    *) die "unknown option: $1" ;;
  esac
done
# Always pristine: NCS leaves unquoted CONFIG_*_CONFIG_FILE strings in the CMake cache that break
# Kconfig whenever CMake re-runs on an existing build directory.
if [ $REL = 1 ]; then
  west build -p always -b m240 --sysbuild -d "$BUILD" "$APP" -- -DCONFIG_M240_DEBUG_LOG=n "$@" \
    > "$APP/build.log" 2>&1
else
  west build -p always -b m240 --no-sysbuild -d "$BUILD" "$APP" -- \
    -DEXTRA_DTC_OVERLAY_FILE="$APP/standalone.overlay" "$@" > "$APP/build.log" 2>&1
fi
if [ $? != 0 ]; then
  grep -E "error|Error" "$APP/build.log" | head -20
  die "build failed (see firmware/m240/build.log)"
fi
# (Sysbuild assigns two image-manager options to the mouse firmware, which has no image manager.)
grep -E "warning:|FLASH:|RAM:" "$APP/build.log" | grep -vE "UPDATEABLE_IMAGE_NUMBER|MCUBOOT_UPDATE_FOOTER_SIZE"
if [ $REL = 0 ]; then
  echo "Built $BUILD/zephyr/zephyr.hex (debug, standalone)"
  exit 0
fi
python3 "$ROOT/scripts/merge_images.py" "$BUILD" "$BUILD/merged.hex" || die "merging the images failed"
VER=$(awk '/^VERSION_MAJOR/{a=$3} /^VERSION_MINOR/{b=$3} /^PATCHLEVEL/{c=$3} END{print a"."b"."c}' "$APP/VERSION")
cp "$BUILD/m240/zephyr/zephyr.signed.bin" "$BUILD/treefiddy-$VER.bin"
echo "Built $BUILD/merged.hex (MCUboot + updater + firmware $VER, for scripts/flash.sh)"
echo "  and $BUILD/treefiddy-$VER.bin (for Bluetooth updates)"
