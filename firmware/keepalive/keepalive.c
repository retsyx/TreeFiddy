/* SPDX-License-Identifier: GPL-3.0-only */
/* Minimal nRF52820 image: keep the SWD debug port unlocked across resets, then sleep.
 * On AAD0+ silicon APPROTECT re-arms on every pin/power reset unless UICR.APPROTECT=HwDisabled (0x5A)
 * AND firmware writes SwDisable (0x5A) to APPROTECT.DISABLE early at boot. */
#include <stdint.h>
#define REG(a) (*(volatile uint32_t *)(a))
#define APPROTECT_DISABLE REG(0x40000558)
#define UICR_APPROTECT    REG(0x10001208)

extern uint32_t _estack;
void reset_handler(void);
static void default_handler(void) { for (;;) { } }

__attribute__((section(".vectors"), used))
const void *vectors[16 + 48] = {
    [0] = &_estack, [1] = reset_handler,
    [2 ... 15] = default_handler,
    [16 ... 63] = default_handler,
};

void reset_handler(void)
{
    APPROTECT_DISABLE = UICR_APPROTECT;   /* same as MDK system_nrf52_approtect.h */
    APPROTECT_DISABLE = 0x5A;
    for (;;) {
        __asm volatile("wfe");
    }
}
