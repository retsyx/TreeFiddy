#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Step 5: flash the firmware through the Pi. A locked chip is unlocked (erased) automatically, and UICR is
# set so the debug port stays usable across resets. Debug builds: the log is then captured on the Pi.
# Usage: scripts/flash.sh [--detach] [file.hex]
#   --detach   release the debugger afterwards (normal power consumption while the wires stay attached)
#   file.hex   image to flash (default: the last build - firmware/m240/build/merged.hex for a release
#              build, firmware/m240/build/zephyr/zephyr.hex for a debug build; in a release bundle,
#              its treefiddy-<version>-swd-flash.hex)
. "$(dirname "$0")/common.sh"
DETACH=0; HEX="$BUILD/zephyr/zephyr.hex"
[ -f "$BUILD/merged.hex" ] && HEX="$BUILD/merged.hex"
[ -n "$BUNDLE" ] && for HEX in "$ROOT"/treefiddy-*-swd-flash.hex; do :; done
while [ $# -gt 0 ]; do
  case "$1" in
    --detach) DETACH=1 ;;
    *.hex) HEX="$1" ;;
    *) die "unknown option: $1" ;;
  esac
  shift
done
[ -f "$HEX" ] || die "$HEX not found (run scripts/build.sh first)"
scp -q "$HEX" "$PI":m240/m240.hex || die "copy to $PI failed (run scripts/setup-pi.sh first)"
pi 'cd ~/m240 && ./flash.sh m240.hex' | grep -E "m240_flash:|Error|APPROTECT" | tee /dev/stderr \
  | grep -q "m240_flash: done" || die "flashing failed"
if [ $DETACH = 1 ]; then
  pi '~/m240/swd_release.sh' > /dev/null && echo "Debugger detached."
  exit 0
fi
. "$ROOT/tools/ncs-env.sh" 2>/dev/null
RTT=$(arm-zephyr-eabi-nm "${HEX%.hex}.elf" 2>/dev/null | awk '/ _SEGGER_RTT$/{print $1}')
if [ -n "$RTT" ]; then
  pi "cd ~/m240 && rm -f rtt.log && python3 rtt_start.py $RTT > /dev/null && (nohup python3 rttlog.py rtt.log > /dev/null 2>&1 < /dev/null &)"
  echo "Flashed (debug build). Follow the log with scripts/log.sh"
else
  echo "Flashed."
fi
echo "Note: the debugger stays attached (the chip draws ~1.8 mA) until scripts/detach.sh or a --detach flash."
