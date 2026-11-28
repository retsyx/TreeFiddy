/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Scroll wheel: mechanical quadrature encoder, A = P0.08, B = P0.29, common to GND,
 * no external pull-ups. Detents sit at BOTH 00 and 11, so one notch = 2 quadrature
 * transitions. Contacts bounce for up to ~35 ms on A; the transition table rejects
 * bounce (it alternates between two adjacent states and cancels out).
 *
 * Power: at a 00 detent both contacts short to GND, so the 13 kOhm internal pull-ups
 * would draw ~300 uA continuously. After WHEEL_IDLE_MS without movement, closed contacts
 * are switched to pull-DOWN (zero current) and sampled by briefly enabling the pull-up:
 * every POLL_MS for the first POLL_FAST_FOR_MS (quick response while the user is still
 * scrolling), then every POLL_SLOW_MS (fewer CPU wake-ups while the mouse sits idle).
 * Open contacts keep their pull-up (no current) and SENSE-edge interrupts.
 *
 * Disabled (setting "wheel", config.c): both pins stay in their reset state (input buffer
 * disconnected, no pull), so the wheel draws no current in any position.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <hal/nrf_gpio.h>

#include "app.h"

LOG_MODULE_REGISTER(wheel, LOG_LEVEL_INF);

#define WHEEL_IDLE_MS CONFIG_M240_WHEEL_IDLE_MS      /* mouse.conf */
#define POLL_MS       CONFIG_M240_WHEEL_POLL_MS      /* mouse.conf: fast polling period */
#define POLL_SLOW_MS  CONFIG_M240_WHEEL_POLL_SLOW_MS /* mouse.conf: slow polling period */
#define FAST_POLLS    (CONFIG_M240_WHEEL_POLL_FAST_FOR_MS / CONFIG_M240_WHEEL_POLL_MS)

static const struct gpio_dt_spec wa = GPIO_DT_SPEC_GET(ZEPHYR_USER, wheel_a_gpios);
static const struct gpio_dt_spec wb = GPIO_DT_SPEC_GET(ZEPHYR_USER, wheel_b_gpios);

/* index = (prev << 2) | cur, state = (A << 1) | B.
 * +1 = B (P0.29) changes first = scroll up / away from the user (verified against a real host;
 * when A (P0.08) leads, the wheel is rolling down). */
static const int8_t qtab[16] = {
	0, +1, -1, 0,
	-1, 0, 0, +1,
	+1, 0, 0, -1,
	0, -1, +1, 0,
};

static bool enabled;
static uint8_t state;
static int8_t acc;
static int8_t last_dir = 1;
static bool lowpower;
static uint32_t fast_polls_left;
static atomic_t steps;
static struct gpio_callback cb;
static struct k_timer idle_timer;
static struct k_timer poll_timer;

static inline uint8_t read_pins(void)
{
	uint32_t in = nrf_gpio_port_in_read(NRF_P0);

	return (((in >> wa.pin) & 1) << 1) | ((in >> wb.pin) & 1);
}

static void process(uint8_t s, bool polled)
{
	if (s == state) {
		return;
	}

	int8_t d = qtab[(state << 2) | s];

	if (d == 0 && polled && ((state == 0 && s == 3) || (state == 3 && s == 0))) {
		/* Polling missed the intermediate state of a whole notch: assume the user
		 * keeps scrolling the same way as last time. */
		d = 2 * last_dir;
	}
	acc += d;
	if (IS_ENABLED(CONFIG_M240_WHEEL_DEBUG)) {
		LOG_INF("%u%u->%u%u d=%d acc=%d %s", state >> 1, state & 1, s >> 1, s & 1, d, acc,
			polled ? "poll" : "isr");
	}
	state = s;

	if (s == 0 || s == 3) { /* detent */
		int n = acc / 2;

		if (n) {
			last_dir = n > 0 ? 1 : -1;
			n *= cfg_get(CFG_WHEEL_MULTIPLIER);
			atomic_add(&steps, cfg_get(CFG_WHEEL_INVERT) ? -n : n);
			app_input_event();
		}
		acc = 0;
	}
}

static void set_pin_mode(const struct gpio_dt_spec *p, bool closed)
{
	if (closed) {
		gpio_pin_interrupt_configure_dt(p, GPIO_INT_DISABLE);
		gpio_pin_configure_dt(p, GPIO_INPUT | GPIO_PULL_DOWN);
	} else {
		gpio_pin_configure_dt(p, GPIO_INPUT | GPIO_PULL_UP);
		gpio_pin_interrupt_configure_dt(p, GPIO_INT_EDGE_BOTH);
	}
}

static void enter_lowpower(void)
{
	/* Pins are read with pull-ups active here, so 'state' is valid */
	set_pin_mode(&wa, !(state & 2));
	set_pin_mode(&wb, !(state & 1));
	lowpower = (state != 3);
	if (IS_ENABLED(CONFIG_M240_WHEEL_DEBUG)) {
		LOG_INF("idle at %u%u -> %s", state >> 1, state & 1, lowpower ? "polling" : "sense");
	}
	if (lowpower) {
		fast_polls_left = FAST_POLLS;
		uint32_t period = fast_polls_left ? POLL_MS : POLL_SLOW_MS;

		k_timer_start(&poll_timer, K_MSEC(period), K_MSEC(period));
	}
}

static void exit_lowpower(void)
{
	k_timer_stop(&poll_timer);
	set_pin_mode(&wa, false);
	set_pin_mode(&wb, false);
	lowpower = false;
}

static void wheel_isr(const struct device *port, struct gpio_callback *gcb, uint32_t pins)
{
	/* The timer callbacks below change the same state from the system timer interrupt, which
	 * has a higher priority than this GPIO interrupt */
	unsigned int key = irq_lock();

	STAT_INC(wheel_irq);
	if (enabled) {
		if (lowpower) {
			exit_lowpower();
			k_busy_wait(3); /* let freshly enabled pull-ups settle */
		}
		process(read_pins(), false);
		k_timer_start(&idle_timer, K_MSEC(WHEEL_IDLE_MS), K_NO_WAIT);
	}
	irq_unlock(key);
}

static void idle_expiry(struct k_timer *t)
{
	enter_lowpower();
}

static void poll_expiry(struct k_timer *t)
{
	const nrf_gpio_pin_pull_t up = NRF_GPIO_PIN_PULLUP, down = NRF_GPIO_PIN_PULLDOWN;
	bool a_closed = !(state & 2), b_closed = !(state & 1);

	STAT_INC(wheel_polls);

	if (a_closed) {
		nrf_gpio_reconfigure(wa.pin, NULL, NULL, &up, NULL, NULL);
	}
	if (b_closed) {
		nrf_gpio_reconfigure(wb.pin, NULL, NULL, &up, NULL, NULL);
	}
	k_busy_wait(3);
	uint8_t s = read_pins();

	if (a_closed) {
		nrf_gpio_reconfigure(wa.pin, NULL, NULL, &down, NULL, NULL);
	}
	if (b_closed) {
		nrf_gpio_reconfigure(wb.pin, NULL, NULL, &down, NULL, NULL);
	}

	if (s != state) {
		exit_lowpower();
		process(s, true);
		k_timer_start(&idle_timer, K_MSEC(WHEEL_IDLE_MS), K_NO_WAIT);
	} else if (fast_polls_left && --fast_polls_left == 0) {
		/* Wheel has been still for POLL_FAST_FOR_MS: switch to slow polling */
		k_timer_start(&poll_timer, K_MSEC(POLL_SLOW_MS), K_MSEC(POLL_SLOW_MS));
	}
}

int wheel_take_steps(void)
{
	return (int)atomic_set(&steps, 0);
}

void wheel_set_enabled(bool on)
{
	unsigned int key = irq_lock();

	if (on && !enabled) {
		exit_lowpower();
		k_busy_wait(3); /* let freshly enabled pull-ups settle */
		state = read_pins();
		acc = 0;
		k_timer_start(&idle_timer, K_MSEC(WHEEL_IDLE_MS), K_NO_WAIT);
	} else if (!on && enabled) {
		k_timer_stop(&idle_timer);
		k_timer_stop(&poll_timer);
		gpio_pin_configure_dt(&wa, GPIO_DISCONNECTED); /* also removes the interrupt */
		gpio_pin_configure_dt(&wb, GPIO_DISCONNECTED);
		lowpower = false;
		atomic_clear(&steps);
	}
	enabled = on;
	irq_unlock(key);
}

void wheel_prepare_sleep(void)
{
	if (!enabled) {
		return;
	}

	unsigned int key = irq_lock();

	k_timer_stop(&idle_timer);
	k_timer_stop(&poll_timer);
	if (lowpower) {
		exit_lowpower();
		k_busy_wait(3);
	}
	state = read_pins();
	/* Closed contacts: pull-down, no SENSE (cannot wake). Open contacts: pull-up + SENSE,
	 * so turning the wheel from a 11 detent wakes the chip from System OFF. */
	enter_lowpower();
	k_timer_stop(&poll_timer);
	irq_unlock(key);
}

int wheel_init(void)
{
	int err;

	if (!gpio_is_ready_dt(&wa) || !gpio_is_ready_dt(&wb)) {
		return -ENODEV;
	}
	k_timer_init(&idle_timer, idle_expiry, NULL);
	k_timer_init(&poll_timer, poll_expiry, NULL);

	gpio_init_callback(&cb, wheel_isr, BIT(wa.pin) | BIT(wb.pin));
	err = gpio_add_callback_dt(&wa, &cb);
	if (err) {
		return err;
	}
	wheel_set_enabled(cfg_get(CFG_WHEEL));
	LOG_INF("wheel %s, state %u%u", enabled ? "ready" : "disabled", state >> 1, state & 1);
	return 0;
}
