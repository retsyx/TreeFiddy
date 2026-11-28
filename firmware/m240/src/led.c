/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * White status LED.
 *
 * The LED sits behind a small LED-driver IC (6 pins, marked "1FI") because a white
 * LED needs more than the 2.0 V rail. Reverse-engineered control (2026-11-27):
 *   - P0.18 = enable (has an external pull-down, so the LED is off by default)
 *   - P0.07 = drive input that must keep toggling while enabled. A static level only
 *     produces a single ~60 ms flash; a continuous pulse train keeps the LED lit with no
 *     visible flicker from 100 Hz to 50 kHz. The waveform shape changes the brightness.
 * The pulse train comes from Zephyr's software PWM (TIMER1 + PPI + GPIOTE), so the CPU is not
 * involved while the LED is lit. Frequency, duty and all blink timings are in mouse.conf.
 *
 * Mode changes are serialised on the system work queue (led_set() may be called from any
 * thread), and every pattern step runs there too.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "app.h"

LOG_MODULE_REGISTER(led, LOG_LEVEL_INF);

#if IS_ENABLED(CONFIG_M240_LED)
static const struct gpio_dt_spec led_en = GPIO_DT_SPEC_GET(ZEPHYR_USER, led_enable_gpios);
static const struct pwm_dt_spec led_drv = PWM_DT_SPEC_GET(ZEPHYR_USER);

#define PERIOD_NS (NSEC_PER_SEC / CONFIG_M240_LED_PWM_HZ)
#define PULSE_NS  ((PERIOD_NS / 100U) * CONFIG_M240_LED_DUTY_PERCENT)

static bool hw_ready;

static void hw_on_wave(uint32_t period_ns, uint32_t pulse_ns)
{
	if (hw_ready) {
		gpio_pin_set_dt(&led_en, 1);
		pwm_set_dt(&led_drv, period_ns, pulse_ns);
	}
}

static void hw_on(void)
{
	hw_on_wave(PERIOD_NS, PULSE_NS);
}

static void hw_off(void)
{
	if (hw_ready) {
		pwm_set_dt(&led_drv, PERIOD_NS, 0); /* P0.07 held low */
		gpio_pin_set_dt(&led_en, 0);
	}
}
#else
static void hw_on_wave(uint32_t period_ns, uint32_t pulse_ns) {}
static void hw_on(void) {}
static void hw_off(void) {}
#endif

#if IS_ENABLED(CONFIG_M240_LED_AB_TEST)
/* Brightness A/B test (mouse.conf: CONFIG_M240_LED_AB_TEST). Repeats:
 *   A lit on_ms -> dark gap_ms -> B lit on_ms -> dark long_gap_ms
 * A debugger may rewrite the waveform/timing fields over SWD at any time (tools/ledab.py);
 * they are re-read at every phase. Normal LED patterns are suppressed while it runs. */
struct led_ab {
	uint32_t magic; /* 'LEDA' */
	uint32_t enable;
	uint32_t a_period_us, a_pulse_us;
	uint32_t b_period_us, b_pulse_us;
	uint32_t on_ms, gap_ms, long_gap_ms;
	uint32_t cycles; /* incremented by the firmware */
};
volatile struct led_ab led_ab = {
	.magic = 0x4C454441, .enable = 1,
	.a_period_us = 1000, .a_pulse_us = 500,   /* A: 1 kHz, 50 % */
	.b_period_us = 1000, .b_pulse_us = 900,   /* B: 1 kHz, 90 % */
	.on_ms = 3000, .gap_ms = 1000, .long_gap_ms = 6000,
};
static int ab_phase;

static void ab_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(ab_work, ab_fn);

static void ab_fn(struct k_work *w)
{
	uint32_t delay;

	if (!led_ab.enable) {
		hw_off();
		ab_phase = 0;
		k_work_reschedule(&ab_work, K_MSEC(500));
		return;
	}
	switch (ab_phase) {
	case 0:
		hw_on_wave(led_ab.a_period_us * 1000U, led_ab.a_pulse_us * 1000U);
		delay = led_ab.on_ms;
		break;
	case 1:
		hw_off();
		delay = led_ab.gap_ms;
		break;
	case 2:
		hw_on_wave(led_ab.b_period_us * 1000U, led_ab.b_pulse_us * 1000U);
		delay = led_ab.on_ms;
		break;
	default:
		hw_off();
		led_ab.cycles++;
		delay = led_ab.long_gap_ms;
		break;
	}
	ab_phase = (ab_phase + 1) % 4;
	k_work_reschedule(&ab_work, K_MSEC(delay));
}
#endif

struct pattern {
	uint16_t on_ms;
	uint16_t off_ms;
	int8_t repeats; /* number of on-flashes, -1 = until changed */
};

static const struct pattern patterns[] = {
	[LED_OFF] = {0, 0, 0},
	[LED_PAIRING] = {CONFIG_M240_LED_PAIRING_ON_MS, CONFIG_M240_LED_PAIRING_OFF_MS, -1},
	[LED_RECONNECTING] = {CONFIG_M240_LED_RECONNECT_ON_MS, CONFIG_M240_LED_RECONNECT_OFF_MS, -1},
	[LED_CONNECTED] = {CONFIG_M240_LED_CONNECTED_MS, 0, 1},
	[LED_LOW_BATTERY] = {CONFIG_M240_LED_LOWBAT_ON_MS, CONFIG_M240_LED_LOWBAT_OFF_MS,
			     CONFIG_M240_LED_LOWBAT_FLASHES},
};

static const char *const names[] = {
	[LED_OFF] = "off", [LED_PAIRING] = "pairing", [LED_RECONNECTING] = "reconnecting",
	[LED_CONNECTED] = "connected", [LED_LOW_BATTERY] = "low-battery",
};

static atomic_t requested = ATOMIC_INIT(LED_OFF);
static enum led_mode current = LED_OFF;
static int remaining;
static bool lit;

static void step_fn(struct k_work *w);
static void apply_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(step_work, step_fn);
static K_WORK_DEFINE(apply_work, apply_fn);

static bool ab_active(void)
{
#if IS_ENABLED(CONFIG_M240_LED_AB_TEST)
	return led_ab.enable;
#else
	return false;
#endif
}

static void step_fn(struct k_work *w)
{
	const struct pattern *p = &patterns[current];

	if (current == LED_OFF || ab_active()) {
		return;
	}
	if (lit) {
		hw_off();
		lit = false;
		if ((p->repeats > 0 && --remaining <= 0) || p->off_ms == 0) {
			/* one-shot pattern finished */
			atomic_cas(&requested, (atomic_val_t)current, LED_OFF);
			current = LED_OFF;
			return;
		}
		k_work_reschedule(&step_work, K_MSEC(p->off_ms));
	} else {
		hw_on();
		lit = true;
		k_work_reschedule(&step_work, K_MSEC(p->on_ms));
	}
}

static void apply_fn(struct k_work *w)
{
	enum led_mode mode = (enum led_mode)atomic_get(&requested);

	if (mode == current || ab_active()) {
		return;
	}
	k_work_cancel_delayable(&step_work);
	hw_off();
	lit = false;
	current = mode;
	remaining = patterns[mode].repeats;
	LOG_INF("led: %s", names[mode]);
	if (mode != LED_OFF) {
		k_work_reschedule(&step_work, K_NO_WAIT);
	}
}

void led_set(enum led_mode mode)
{
	atomic_set(&requested, mode);
	k_work_submit(&apply_work);
}

void led_off_now(void)
{
	/* Synchronous variant for the power-off path (caller runs on the system work queue) */
	atomic_set(&requested, LED_OFF);
	k_work_cancel_delayable(&step_work);
#if IS_ENABLED(CONFIG_M240_LED_AB_TEST)
	k_work_cancel_delayable(&ab_work);
#endif
	current = LED_OFF;
	lit = false;
	hw_off();
}

int led_init(void)
{
#if IS_ENABLED(CONFIG_M240_LED)
	if (!gpio_is_ready_dt(&led_en) || !pwm_is_ready_dt(&led_drv)) {
		LOG_ERR("LED hardware not ready");
		return -ENODEV;
	}
	int err = gpio_pin_configure_dt(&led_en, GPIO_OUTPUT_INACTIVE);

	if (err) {
		return err;
	}
	hw_ready = true;
	hw_off();
#endif
#if IS_ENABLED(CONFIG_M240_LED_AB_TEST)
	LOG_WRN("LED brightness A/B test mode active (CONFIG_M240_LED_AB_TEST)");
	k_work_reschedule(&ab_work, K_SECONDS(2));
#endif
	return 0;
}
