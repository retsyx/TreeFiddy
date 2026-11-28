/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * MCUboot status hook: just before MCUboot jumps to an image (mouse firmware or updater),
 * write-protect MCUboot and the updater with the nRF52820's ACL. The protection lasts until the next
 * reset, so no firmware - whatever gets uploaded - can erase the way back to the updater.
 *
 * Skipped while a debugger is attached (DHCSR.C_DEBUGEN): the ACL also blocks the debugger's NVMC
 * writes, and SWD flashing must be able to replace both regions.
 */
#include <zephyr/devicetree.h>
#include <zephyr/storage/flash_map.h>
#include <cmsis_core.h>
#include <hal/nrf_acl.h>

#include "bootutil/mcuboot_status.h"

void mcuboot_status_change(mcuboot_status_type_t status)
{
	if (status != MCUBOOT_STATUS_BOOTABLE_IMAGE_FOUND) {
		return;
	}
	if (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) {
		return;
	}
	nrf_acl_region_set(NRF_ACL, 0, PARTITION_OFFSET(boot_partition),
			   PARTITION_SIZE(boot_partition), NRF_ACL_PERM_READ_NO_WRITE);
	nrf_acl_region_set(NRF_ACL, 1, PARTITION_OFFSET(slot1_partition),
			   PARTITION_SIZE(slot1_partition), NRF_ACL_PERM_READ_NO_WRITE);
}
