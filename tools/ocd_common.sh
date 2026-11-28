# SPDX-License-Identifier: GPL-3.0-only
# Shared by the Pi-side scripts (sourced, not run).

# Stop the RTT logger (rttlog.py) and OpenOCD, so the caller owns the SWD port
ocd_stop() {
  [ -f /tmp/rttlog.pid ] && kill "$(cat /tmp/rttlog.pid)" 2>/dev/null; rm -f /tmp/rttlog.pid
  sudo pkill -x openocd 2>/dev/null
  for i in $(seq 40); do pgrep -x openocd > /dev/null || break; sleep 0.25; done
}

# ocd_stop, then let the Pi drive SWCLK: its level-shifter direction pin (GPIO22) high
ocd_prepare() {
  ocd_stop
  sudo pinctrl set 22 op dh
}
