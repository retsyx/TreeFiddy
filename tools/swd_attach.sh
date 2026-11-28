#!/bin/sh
# Re-attach the debugger after swd_release.sh (run on the Pi)
cd "$(dirname "$0")" && ./ocd_server.sh
