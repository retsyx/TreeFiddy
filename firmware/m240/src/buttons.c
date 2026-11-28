/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Buttons: left P0.16, right P0.30, middle P0.00, pairing P0.01; all short to GND,
 * internal pull-ups, SENSE-based edge interrupts (also System OFF wake sources).
 * "Eager" debounce: an edge is reported immediately, further changes of the same button
 * within DEBOUNCE_MS are ignored and the final level is re-checked afterwards.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "app.h"

LOG_MODULE_REGISTER(buttons, LOG_LEVEL_INF);

#define DEBOUNCE_MS CONFIG_M240_DEBOUNCE_MS /* mouse.conf */

enum { B_LEFT, B_RIGHT, B_MIDDLE, B_PAIR, B_COUNT };

static const struct gpio_dt_spec btn[B_COUNT] = {
	[B_LEFT] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_left_gpios),
	[B_RIGHT] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_right_gpios),
	[B_MIDDLE] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_middle_gpios),
	[B_PAIR] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_pair_gpios),
};

static struct gpio_callback cb;
static struct k_work_delayable recheck_work;
static atomic_t stable;
static int64_t t_change[B_COUNT];

static uint8_t read_raw(void)
{
	uint8_t m = 0;

	for (int i = 0; i < B_COUNT; i++) {
		if (gpio_pin_get_dt(&btn[i]) == 1) {
			m |= BIT(i);
		}
	}
	return m;
}

static void evaluate(void)
{
	unsigned int key = irq_lock();
	int64_t now = k_uptime_get();
	uint8_t cur = (uint8_t)atomic_get(&stable);
	uint8_t changed = read_raw() ^ cur;
	uint8_t accepted = 0;
	bool recheck = false;

	for (int i = 0; i < B_COUNT; i++) {
		if (!(changed & BIT(i))) {
			continue;
		}
		if (now - t_change[i] >= DEBOUNCE_MS) {
			cur ^= BIT(i);
			t_change[i] = now;
			accepted |= BIT(i);
		} else {
			recheck = true;
		}
	}
	atomic_set(&stable, cur);
	irq_unlock(key);

	if (recheck) {
		k_work_reschedule(&recheck_work, K_MSEC(DEBOUNCE_MS));
	}
	if (accepted & BIT(B_PAIR)) {
		app_pair_button(cur & BIT(B_PAIR));
	}
	if (accepted & (BIT(B_LEFT) | BIT(B_RIGHT) | BIT(B_MIDDLE))) {
		app_input_event();
	}
}

static void button_isr(const struct device *port, struct gpio_callback *gcb, uint32_t pins)
{
	STAT_INC(button_irq);
	evaluate();
}

static void recheck_fn(struct k_work *w)
{
	evaluate();
}

uint8_t buttons_get(void)
{
	uint8_t s = (uint8_t)atomic_get(&stable);

	if (cfg_get(CFG_SWAP_BUTTONS)) { /* left-handed */
		s = (s & ~(BIT(B_LEFT) | BIT(B_RIGHT))) | ((s & BIT(B_LEFT)) << 1) |
		    ((s & BIT(B_RIGHT)) >> 1);
	}
	/* HID button bits: 0 = left, 1 = right, 2 = middle */
	return s & (BTN_LEFT | BTN_RIGHT | BTN_MIDDLE);
}

bool buttons_pair_pressed(void)
{
	return atomic_get(&stable) & BIT(B_PAIR);
}

void buttons_prepare_sleep(void)
{
	/* Nothing to do: pull-ups + SENSE edge detection stay armed in System OFF */
}

int buttons_init(void)
{
	int err;
	uint32_t mask = 0;

	k_work_init_delayable(&recheck_work, recheck_fn);
	for (int i = 0; i < B_COUNT; i++) {
		if (!gpio_is_ready_dt(&btn[i])) {
			return -ENODEV;
		}
		err = gpio_pin_configure_dt(&btn[i], GPIO_INPUT);
		if (err) {
			return err;
		}
		mask |= BIT(btn[i].pin);
	}
	gpio_init_callback(&cb, button_isr, mask);
	err = gpio_add_callback_dt(&btn[0], &cb);
	if (err) {
		return err;
	}
	atomic_set(&stable, read_raw());
	for (int i = 0; i < B_COUNT; i++) {
		err = gpio_pin_interrupt_configure_dt(&btn[i], GPIO_INT_EDGE_BOTH);
		if (err) {
			return err;
		}
	}
	return 0;
}
