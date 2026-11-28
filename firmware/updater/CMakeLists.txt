# SPDX-License-Identifier: GPL-3.0-only
# Tree Fiddy updater: MCUboot's BLE firmware loader image (slot1_partition). Built by sysbuild as part of
# the release image set (firmware/m240/sysbuild/CMakeLists.txt), which also supplies the M240 board root.
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(treefiddy_updater)

target_sources(app PRIVATE src/main.c)
