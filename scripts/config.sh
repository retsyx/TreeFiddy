#!/bin/sh
# Show or change the mouse's settings over Bluetooth (release and debug builds). The mouse must be
# paired with this computer and awake. Builds the tool first if needed (needs Go).
# Usage: scripts/config.sh                  list the settings with their values and defaults
#        scripts/config.sh name=value ...   change settings, e.g. invert_x=on sensitivity=133
#        scripts/config.sh defaults         back to the defaults (mouse.conf) of the firmware
exec "$(dirname "$0")/update.sh" -config "$@"
