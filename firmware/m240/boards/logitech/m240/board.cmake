# SPDX-License-Identifier: GPL-3.0-only
# Flashing is done through a Raspberry Pi bit-banging SWD (see tools/flash.sh); no west runner.
include(${ZEPHYR_BASE}/boards/common/openocd-nrf5.board.cmake)
