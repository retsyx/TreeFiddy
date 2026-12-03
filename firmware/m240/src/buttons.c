/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Buttons: left P0.16, right P0.30, middle P0.00, pairing (bottom) P0.01; all short to GND,
 * internal pull-ups, SENSE-based edge interrupts (also System OFF wake sources).
 * "Eager" debounce: an edge is reported immediately, further changes of the same button
 * within DEBOUNCE_MS are ignored and the final level is re-checked afterwards.
 * The left, right and middle buttons do what their settings say (enum btn_fn); the bottom button
 * always pairs. A button set to "none" has no interrupt: it neither reports nor wakes the mouse.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "app.h"

LOG_MODULE_REGISTER(buttons, LOG_LEVEL_INF);

#define DEBOUNCE_MS CONFIG_M240_DEBOUNCE_MS /* mouse.conf */

/* Physical buttons */
enum { B_LEFT, B_RIGHT, B_MIDDLE, B_PAIR, B_COUNT };

static const struct gpio_dt_spec btn[B_COUNT] = {
	[B_LEFT] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_left_gpios),
	[B_RIGHT] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_right_gpios),
	[B_MIDDLE] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_middle_gpios),
	[B_PAIR] = GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_pair_gpios),
};

/* The settings of the remappable buttons */
static const enum cfg_id btn_cfg[B_PAIR] = {
	[B_LEFT] = CFG_LEFT_BUTTON,
	[B_RIGHT] = CFG_RIGHT_BUTTON,
	[B_MIDDLE] = CFG_MIDDLE_BUTTON,
};

/* Function bits double as HID button bits */
BUILD_ASSERT(BIT(BTN_FN_LEFT) == BTN_LEFT && BIT(BTN_FN_RIGHT) == BTN_RIGHT &&
	     BIT(BTN_FN_MIDDLE) == BTN_MIDDLE);

static struct gpio_callback cb;
static struct k_work_delayable recheck_work;
static atomic_t stable; /* debounced physical buttons, bits by B_* */
static int64_t t_change[B_COUNT];

static int function_of(int b)
{
	return b == B_PAIR ? BTN_FN_PAIR : cfg_get(btn_cfg[b]);
}

/* What the buttons in 'pressed' do: bits by enum btn_fn, without BTN_FN_NONE */
static uint8_t functions(uint8_t pressed)
{
	uint8_t f = 0;

	for (int i = 0; i < B_COUNT; i++) {
		if (pressed & BIT(i)) {
			f |= BIT(function_of(i));
		}
	}
	return f & ~BIT(BTN_FN_NONE);
}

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
	uint8_t prev = (uint8_t)atomic_get(&stable);
	uint8_t cur = prev;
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
	if ((functions(prev) ^ functions(cur)) & BIT(BTN_FN_PAIR)) {
		app_pair_button(functions(cur) & BIT(BTN_FN_PAIR)); /* also an input event */
	} else if (functions(accepted)) {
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
	/* HID button bits: 0 = left, 1 = right, 2 = middle */
	return functions(atomic_get(&stable)) & (BTN_LEFT | BTN_RIGHT | BTN_MIDDLE);
}

bool buttons_pair_pressed(void)
{
	return functions(atomic_get(&stable)) & BIT(BTN_FN_PAIR);
}

bool buttons_bottom_pressed(void)
{
	return atomic_get(&stable) & BIT(B_PAIR);
}

void buttons_prepare_sleep(void)
{
	/* Nothing to do: pull-ups + SENSE edge detection stay armed in System OFF */
}

/* Edge interrupts (and so System OFF wake-up) for every button that does something */
static int arm(void)
{
	for (int i = 0; i < B_COUNT; i++) {
		int err = gpio_pin_interrupt_configure_dt(
			&btn[i], function_of(i) == BTN_FN_NONE ? GPIO_INT_DISABLE : GPIO_INT_EDGE_BOTH);

		if (err) {
			return err;
		}
	}
	return 0;
}

void buttons_remap(void)
{
	int err = arm();

	if (err) {
		LOG_ERR("button interrupts: %d", err);
	}
	/* A button without an interrupt may have changed unnoticed: catch up before it reports */
	evaluate();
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
	return arm();
}
