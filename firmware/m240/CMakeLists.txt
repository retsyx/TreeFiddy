# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.20.0)

# Board definition for the Logitech M240 PCB lives in this repository.
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

# All user-tunable settings live in mouse.conf, merged on top of prj.conf.
list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/mouse.conf)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(treefiddy)

target_sources(app PRIVATE
	src/main.c
	src/config.c
	src/hid.c
	src/sensor.c
	src/wheel.c
	src/buttons.c
	src/battery.c
	src/led.c
)
# Release builds (sysbuild + MCUboot): the service the host tool updates the firmware through
target_sources_ifdef(CONFIG_BOOTLOADER_MCUBOOT app PRIVATE src/update.c)
