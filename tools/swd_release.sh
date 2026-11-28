#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fully detach the debugger for power measurements (run on the Pi):
# stop RTT polling, clear the DAP power-up requests (lets the nRF52 leave debug-interface mode),
# stop OpenOCD and park the level shifter with its mouse side high-impedance (DIR = mouse->Pi).
cd "$(dirname "$0")"
[ -f /tmp/rttlog.pid ] && kill $(cat /tmp/rttlog.pid) 2>/dev/null; rm -f /tmp/rttlog.pid
if pgrep -x openocd >/dev/null; then
  python3 -c "
from ocd import OCD
o = OCD()
o.cmd('rtt stop')
print('DP CTRL/STAT before:', o.cmd('format 0x%08x [nrf52.dap dpreg 4]'))
o.cmd('nrf52.dap dpreg 4 0')
print('DP CTRL/STAT after: ', o.cmd('format 0x%08x [nrf52.dap dpreg 4]'))
o.cmd('shutdown')
" 2>&1
fi
sudo pkill -x openocd 2>/dev/null
for i in $(seq 40); do pgrep -x openocd >/dev/null || break; sleep 0.25; done
sudo pinctrl set 22 op dl      # SWCLK channel direction: mouse -> Pi (mouse side = input)
sudo pinctrl set 25 op dl      # SWDIO channel direction: mouse -> Pi
sudo pinctrl set 23 ip pn      # Pi-side lines: inputs, no pull
sudo pinctrl set 24 ip pn
sudo pinctrl get 22-25
echo "debugger detached; run swd_attach.sh to reconnect"
