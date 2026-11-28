# SPDX-License-Identifier: GPL-3.0-only
# Only part of the MCUboot image (added through mcuboot_EXTRA_ZEPHYR_MODULES in ../CMakeLists.txt).
if(CONFIG_MCUBOOT_ACTION_HOOKS)
  zephyr_library()
  zephyr_library_sources(flash_lock.c)
  zephyr_library_include_directories(${ZEPHYR_MCUBOOT_MODULE_DIR}/boot/bootutil/include)

  # Hash-check each image once and record the result in its slot trailer instead of on every boot:
  # hashing the mouse firmware takes ~340 ms on the nRF52820 (no flash cache), added to every wake
  # from deep sleep. firmware_loader.c supports this, but Kconfig only offers BOOT_VALIDATE_SLOT0_ONCE
  # for single-slot mode. Safe here: the updater scrambles slot0's trailer before writing an upload,
  # so an interrupted upload is still hash-checked (and rejected).
  zephyr_compile_definitions(MCUBOOT_VALIDATE_PRIMARY_SLOT_ONCE)
endif()
