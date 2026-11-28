#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Step 3: erase the mouse - removes the Logitech firmware PERMANENTLY and unlocks the debug port.
# Usage: scripts/erase.sh [-y]        -y  skip the confirmation prompt
. "$(dirname "$0")/common.sh"
if [ "$1" != "-y" ]; then
  echo "This permanently erases the mouse's nRF52820; the Logitech firmware cannot be restored."
  printf "Type ERASE to continue: "; read answer
  [ "$answer" = "ERASE" ] || die "aborted"
fi
# OpenOCD prints the CTRL-AP status register as "1" or "0x00000001", depending on its version
pi '~/m240/erase.sh' | tee /dev/stderr | grep -qE "APPROTECTSTATUS=(0x0*)?1([^0-9a-fA-F]|$)" \
  || die "erase did not unlock the chip"
echo "Erased. Flash the firmware next (scripts/flash.sh) - a blank chip re-locks at its next power-on."
