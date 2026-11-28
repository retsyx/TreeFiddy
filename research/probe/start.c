/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#define REG(a) (*(volatile uint32_t *)(a))
extern uint32_t _estack, _sbss, _ebss, _sdata, _edata, _sidata;
int main_loop(void);
void reset_handler(void)
{
    REG(0x40000558) = REG(0x10001208);   /* APPROTECT.DISABLE <- UICR.APPROTECT */
    REG(0x40000558) = 0x5A;
    for (uint32_t *s = &_sidata, *d = &_sdata; d < &_edata;) *d++ = *s++;
    for (uint32_t *d = &_sbss; d < &_ebss;) *d++ = 0;
    main_loop();
    for (;;) { }
}
static void default_handler(void) { for (;;) { } }
__attribute__((section(".vectors"), used))
const void *vectors[16 + 48] = { [0] = &_estack, [1] = reset_handler, [2 ... 63] = default_handler };
