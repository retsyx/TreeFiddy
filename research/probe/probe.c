/* SPDX-License-Identifier: GPL-3.0-only */
/* nRF52820 hardware-probe firmware for the Logitech M240.
 * Host (SWD) writes a command into the mailbox at 0x20004000 and polls until cmd==0.
 * Implements PixArt-style 2-wire/3-wire serial bit-banging, a fast GPIO sampler and
 * a GPIO square-wave generator.
 * NB: the nRF52820 has no DWT cycle counter (NOCYCCNT=1), so TIMER1 @16 MHz is the timebase. */
#include <stdint.h>
#define REG(a) (*(volatile uint32_t *)(a))
#define P0_OUT    REG(0x50000504)
#define P0_OUTSET REG(0x50000508)
#define P0_OUTCLR REG(0x5000050C)
#define P0_IN     REG(0x50000510)
#define PIN_CNF(n) REG(0x50000700 + 4*(n))

#define T1_START     REG(0x40009000)
#define T1_CAPTURE0  REG(0x40009040)
#define T1_MODE      REG(0x40009504)
#define T1_BITMODE   REG(0x40009508)
#define T1_PRESCALER REG(0x40009510)
#define T1_CC0       REG(0x40009540)
static inline uint32_t now(void) { T1_CAPTURE0 = 1; return T1_CC0; }   /* 16 MHz ticks */

struct mbox {
    uint32_t magic, cmd, status, seq;
    uint32_t arg[12];
    uint32_t result[48];
};
#define MB ((volatile struct mbox *)0x20004000)
#define BUF ((volatile uint32_t *)0x20005000)   /* 12 KB = 3072 words */
#define BUF_WORDS 3072

#define CNF_OUT 0x1
#define CNF_IN_PU 0xC
#define CNF_IN_PD 0x4
#define CNF_IN_NP 0x0

static uint32_t half = 16;   /* half SCLK period in 16 MHz ticks (16 = 1 us) */

static void delay_ticks(uint32_t c) { uint32_t s = now(); while ((now() - s) < c) { } }
static void delay_us(uint32_t us) { delay_ticks(us * 16); }

static inline void pin_set(int p, int v) { if (v) P0_OUTSET = 1u << p; else P0_OUTCLR = 1u << p; }
static inline int pin_get(int p) { return (P0_IN >> p) & 1; }
static void pin_out(int p, int v) { pin_set(p, v); PIN_CNF(p) = CNF_OUT; }
static void pin_in(int p, uint32_t cnf) { PIN_CNF(p) = cnf; }

/* PixArt serial: SCLK idles high, host changes SDIO while SCLK low, device samples on rising edge.
 * Read: 8 address bits (bit7=0), release SDIO, wait, device drives data after each falling edge. */
static void pix_tx(int sclk, int sdio, uint8_t b)
{
    pin_out(sdio, 0);
    for (int i = 7; i >= 0; i--) {
        pin_set(sclk, 0);
        pin_set(sdio, (b >> i) & 1);
        delay_ticks(half);
        pin_set(sclk, 1);
        delay_ticks(half);
    }
}
static uint8_t pix_rx(int sclk, int sdio)
{
    uint8_t v = 0;
    for (int i = 7; i >= 0; i--) {
        pin_set(sclk, 0);
        delay_ticks(half);
        pin_set(sclk, 1);
        delay_ticks(half / 2);
        v = (v << 1) | pin_get(sdio);
        delay_ticks(half / 2);
    }
    return v;
}
static int g_ncs = -1;
static uint32_t g_trad = 5;   /* address->data turnaround, us */
static uint8_t pix_read(int sclk, int sdio, uint8_t addr)
{
    if (g_ncs >= 0) { pin_set(g_ncs, 0); delay_us(1); }
    pix_tx(sclk, sdio, addr & 0x7F);
    pin_in(sdio, CNF_IN_PU);
    delay_us(g_trad);
    uint8_t v = pix_rx(sclk, sdio);
    if (g_ncs >= 0) { delay_us(1); pin_set(g_ncs, 1); }
    delay_us(2);
    return v;
}
static void pix_write(int sclk, int sdio, uint8_t addr, uint8_t val)
{
    if (g_ncs >= 0) { pin_set(g_ncs, 0); delay_us(1); }
    pix_tx(sclk, sdio, addr | 0x80);
    pix_tx(sclk, sdio, val);
    pin_in(sdio, CNF_IN_PU);
    if (g_ncs >= 0) { delay_us(1); pin_set(g_ncs, 1); }
    delay_us(20);
}
/* 2-wire resync: hold SCLK low then high (PixArt "re-synchronous serial interface"). */
static void pix_resync(int sclk, uint32_t low_us, uint32_t high_us)
{
    pin_set(sclk, 0); delay_us(low_us);
    pin_set(sclk, 1); delay_us(high_us);
}

static void cmd_scan(void)
{
    uint32_t mask = MB->arg[0], others = MB->arg[1];
    uint32_t low_us = MB->arg[2], high_us = MB->arg[3];
    uint32_t n = 0;
    g_ncs = -1;
    for (int a = 0; a < 32; a++) {
        if (!(mask >> a & 1)) continue;
        for (int b = 0; b < 32; b++) {
            if (a == b || !(mask >> b & 1)) continue;
            for (int p = 0; p < 32; p++) if (mask >> p & 1) pin_in(p, others);
            pin_out(a, 1);
            pin_in(b, CNF_IN_PU);
            delay_us(100);
            pix_resync(a, low_us, high_us);
            uint8_t r[4];
            for (int k = 0; k < 4; k++) r[k] = pix_read(a, b, (uint8_t)(k & 1));
            if (n < BUF_WORDS / 2) {
                BUF[2*n] = (a << 8) | b;
                BUF[2*n+1] = r[0] | (r[1] << 8) | (r[2] << 16) | (r[3] << 24);
                n++;
            }
        }
    }
    for (int p = 0; p < 32; p++) if (mask >> p & 1) pin_in(p, CNF_IN_PU);
    MB->result[0] = n;
}

/* 3-wire scan: every ordered (ncs, sclk, sdio) triple in mask; NCS toggled around each read. */
static void cmd_scan3(void)
{
    uint32_t mask = MB->arg[0], others = MB->arg[1];
    uint32_t n = 0;
    for (int c = 0; c < 32; c++) {
        if (!(mask >> c & 1)) continue;
        for (int a = 0; a < 32; a++) {
            if (a == c || !(mask >> a & 1)) continue;
            for (int b = 0; b < 32; b++) {
                if (b == a || b == c || !(mask >> b & 1)) continue;
                for (int p = 0; p < 32; p++) if (mask >> p & 1) pin_in(p, others);
                pin_out(c, 1);
                pin_out(a, 1);
                pin_in(b, CNF_IN_PU);
                delay_us(50);
                g_ncs = c;
                uint8_t r[4];
                for (int k = 0; k < 4; k++) { r[k] = pix_read(a, b, (uint8_t)(k & 1)); delay_us(20); }
                g_ncs = -1;
                if (n < BUF_WORDS / 2) {
                    BUF[2*n] = (c << 16) | (a << 8) | b;
                    BUF[2*n+1] = r[0] | (r[1] << 8) | (r[2] << 16) | (r[3] << 24);
                    n++;
                }
            }
        }
    }
    for (int p = 0; p < 32; p++) if (mask >> p & 1) pin_in(p, CNF_IN_PU);
    MB->result[0] = n;
}

/* Square wave on a set of pins: arg0=mask, arg1=high ticks, arg2=duration ms, arg3=mask driven low meanwhile,
 * arg4=low ticks (0 = same as high), arg5=pin config to restore afterwards (0 = input no pull) */
static void cmd_square(void)
{
    uint32_t mask = MB->arg[0], hi = MB->arg[1], ms = MB->arg[2], lowmask = MB->arg[3];
    uint32_t lo = MB->arg[4] ? MB->arg[4] : hi, restore = MB->arg[5];
    for (int p = 0; p < 32; p++) {
        if (lowmask >> p & 1) pin_out(p, 0);
        if (mask >> p & 1) pin_out(p, 0);
    }
    uint32_t t = now(), end = t + ms * 16000u;
    while ((int32_t)(end - t) > 0) {
        P0_OUTSET = mask; t += hi; while ((int32_t)(now() - t) < 0) { }
        P0_OUTCLR = mask; t += lo; while ((int32_t)(now() - t) < 0) { }
    }
    for (int p = 0; p < 32; p++) if ((mask | lowmask) >> p & 1) pin_in(p, restore);
}

/* Waveform engine: arg0 = nsteps. BUF[5*i..5*i+4] = {outset, outclr, dirset, dirclr, delay_ticks}.
 * After each step's delay, P0.IN is stored at BUF[2048 + i]. */
#define P0_DIRSET REG(0x50000518)
#define P0_DIRCLR REG(0x5000051C)
static void cmd_wave(void)
{
    uint32_t n = MB->arg[0];
    if (n > 400) n = 400;
    uint32_t t = now();
    for (uint32_t i = 0; i < n; i++) {
        volatile uint32_t *s = &BUF[5*i];
        if (s[0]) P0_OUTSET = s[0];
        if (s[1]) P0_OUTCLR = s[1];
        if (s[2]) P0_DIRSET = s[2];
        if (s[3]) P0_DIRCLR = s[3];
        t += s[4];
        while ((int32_t)(now() - t) < 0) { }
        BUF[2048 + i] = P0_IN;
    }
    MB->result[0] = n;
}

int main_loop(void)
{
    T1_MODE = 0; T1_BITMODE = 3; T1_PRESCALER = 0; T1_START = 1;
    MB->cmd = 0; MB->status = 0; MB->seq = 0;
    MB->magic = 0xB0B0CAFE;
    for (;;) {
        uint32_t c = MB->cmd;
        if (!c) continue;
        MB->status = 1;
        switch (c) {
        case 1: MB->result[0] = MB->arg[0] + 1; MB->result[1] = now(); break;   /* ping */
        case 2: {                                                         /* read regs */
            int sclk = MB->arg[0], sdio = MB->arg[1];
            g_ncs = (int)MB->arg[2] < 32 ? (int)MB->arg[2] : -1;
            if (MB->arg[5]) half = MB->arg[5];
            if (MB->arg[6]) g_trad = MB->arg[6];
            if (g_ncs >= 0) pin_out(g_ncs, 1);
            pin_out(sclk, 1); pin_in(sdio, CNF_IN_PU);
            uint32_t a0 = MB->arg[3], cnt = MB->arg[4];
            for (uint32_t i = 0; i < cnt && i < 48; i++) MB->result[i] = pix_read(sclk, sdio, (uint8_t)(a0 + i));
            break; }
        case 3: {                                                         /* write reg */
            int sclk = MB->arg[0], sdio = MB->arg[1];
            g_ncs = (int)MB->arg[2] < 32 ? (int)MB->arg[2] : -1;
            if (g_ncs >= 0) pin_out(g_ncs, 1);
            pin_out(sclk, 1); pin_in(sdio, CNF_IN_PU);
            pix_write(sclk, sdio, (uint8_t)MB->arg[3], (uint8_t)MB->arg[4]);
            break; }
        case 4: cmd_scan(); break;
        case 5: {                                                         /* sample P0.IN */
            uint32_t n = MB->arg[0] < BUF_WORDS ? MB->arg[0] : BUF_WORDS, iv = MB->arg[1];
            uint32_t t = now();
            for (uint32_t i = 0; i < n; i++) { BUF[i] = P0_IN; t += iv; while ((int32_t)(now() - t) < 0) { } }
            MB->result[0] = n; break; }
        case 6: pix_resync(MB->arg[0], MB->arg[1], MB->arg[2]); break;     /* resync on sclk */
        case 7: delay_us(MB->arg[0]); break;
        case 8: cmd_square(); break;
        case 9: cmd_wave(); break;
        case 10: cmd_scan3(); break;
        default: MB->result[0] = 0xDEAD; break;
        }
        MB->seq++;
        MB->status = 0;
        MB->cmd = 0;
    }
}
