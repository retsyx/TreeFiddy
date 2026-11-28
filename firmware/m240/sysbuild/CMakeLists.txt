# SPDX-License-Identifier: GPL-3.0-only
# Sysbuild entry point for release builds: MCUboot + mouse firmware (slot0) + BLE updater (slot1).
cmake_minimum_required(VERSION 3.20.0)

# The M240 board definition lives in this repository; sysbuild passes it on to every image.
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)

# MCUboot gets a status hook that write-protects MCUboot and the updater before any image runs.
set(mcuboot_EXTRA_ZEPHYR_MODULES ${CMAKE_CURRENT_LIST_DIR}/mcuboot_hooks
    CACHE INTERNAL "Tree Fiddy MCUboot hooks")

find_package(Sysbuild REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(sysbuild LANGUAGES)
