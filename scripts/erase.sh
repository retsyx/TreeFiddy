#!/bin/sh
# Step 3: erase the mouse - removes the Logitech firmware PERMANENTLY and unlocks the debug port.
# Usage: scripts/erase.sh [-y]        -y  skip the confirmation prompt
. "$(dirname "$0")/common.sh"
if [ "$1" != "-y" ]; then
  echo "This permanently erases the mouse's nRF52820; the Logitech firmware cannot be restored."
  printf "Type ERASE to continue: "; read answer
  [ "$answer" = "ERASE" ] || die "aborted"
fi
pi '~/m240/erase.sh' | tee /dev/stderr | grep -q "APPROTECTSTATUS=1" || die "erase did not unlock the chip"
echo "Erased. Flash the firmware next (scripts/flash.sh) - a blank chip re-locks at its next power-on."
