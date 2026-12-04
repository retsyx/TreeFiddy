/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Tree Fiddy (firmware for the Logitech M240) - module interfaces.
 */
#ifndef M240_APP_H_
#define M240_APP_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>

#define ZEPHYR_USER DT_PATH(zephyr_user)

/* ---- activity counters, debug builds (readable over SWD via 'm240_stats', tools/stats.py) ---- */
#if IS_ENABLED(CONFIG_M240_DEBUG_LOG)
struct m240_stats {
	uint32_t magic;        /* 'STAT' */
	uint32_t motion_irq;   /* MOTION line (P0.17) interrupts */
	uint32_t motion_reads; /* sensor reads that returned motion */
	uint32_t motion_empty; /* sensor reads without the motion bit */
	uint32_t wheel_irq;    /* wheel contact interrupts */
	uint32_t wheel_polls;  /* low-power wheel polls (resting on a 00 detent) */
	uint32_t button_irq;   /* button interrupts */
	uint32_t reports;      /* HID reports queued */
	uint32_t idle_resets;  /* input events that restarted the idle (deep sleep) timer */
};
extern volatile struct m240_stats m240_stats;
#define STAT_INC(field) (m240_stats.field++)
#else
#define STAT_INC(field) ((void)0)
#endif

/* ---- main.c: event sink for all input modules (callable from ISR) ---- */
void app_input_event(void);          /* new input data available -> schedule report */
void app_pair_button(bool pressed);  /* pairing button edge (debounced) */

/* ---- config.c: settings changeable over Bluetooth, defaults from mouse.conf ---- */
enum cfg_id {
	CFG_INVERT_X,
	CFG_INVERT_Y,
	CFG_SENSITIVITY,      /* percent */
	CFG_LEFT_BUTTON,      /* enum btn_fn */
	CFG_RIGHT_BUTTON,
	CFG_MIDDLE_BUTTON,
	CFG_WHEEL,
	CFG_WHEEL_INVERT,
	CFG_WHEEL_MULTIPLIER,
	CFG_COUNT
};
int config_init(void);               /* after hid_init(), before the input modules start */
int cfg_get(enum cfg_id id);         /* callable from ISR */
/* Writes that change the mouse carry the key of its password, if it has one (config.c) */
#define CFG_KEY_LEN 8
int cfg_authorize(const uint8_t *key); /* 0 if allowed (no password, or key matches; key NULL
					* if none was sent), else a BT_GATT_ERR() */
void cfg_clear_password(void);         /* a new host has paired */

/* ---- buttons.c ---- */
#define BTN_LEFT   BIT(0)
#define BTN_RIGHT  BIT(1)
#define BTN_MIDDLE BIT(2)
/* What the left, right and middle buttons do (settings); the bottom button always pairs.
 * Values of the settings: keep the order (CMakeLists.txt and the host tool list the names). */
enum btn_fn { BTN_FN_LEFT, BTN_FN_RIGHT, BTN_FN_MIDDLE, BTN_FN_PAIR, BTN_FN_NONE, BTN_FN_COUNT };
int buttons_init(void);
void buttons_remap(void);            /* after a change of the button settings */
uint8_t buttons_get(void);           /* debounced HID button mask (L/R/M), after the mapping */
bool buttons_pair_pressed(void);     /* a button that pairs is held (debounced) */
bool buttons_bottom_pressed(void);   /* the bottom button is held (debounced) */
void buttons_prepare_sleep(void);

/* ---- wheel.c ---- */
int wheel_init(void);
int wheel_take_steps(void);          /* detents since last call, + = scroll up */
void wheel_set_enabled(bool on);
void wheel_prepare_sleep(void);

/* ---- sensor.c ---- */
int sensor_init(void);
bool sensor_motion_pending(void);    /* MOTION line asserted */
bool sensor_read_motion(int16_t *dx, int16_t *dy);
void sensor_prepare_sleep(void);
void sensor_debug_dump(void);

/* ---- battery.c ---- */
int battery_measure_mv(void);        /* AA cell voltage in mV */
uint8_t battery_level_pct(int mv);

/* ---- hid.c ---- */
struct bt_conn;
int hid_init(void);
void hid_connected(struct bt_conn *conn);
void hid_disconnected(struct bt_conn *conn);
int hid_max_delta(void);             /* per-report X/Y limit (127 in boot protocol) */
/* Send one mouse report; returns 0 when queued, -EACCES if host has not subscribed. */
int hid_send(struct bt_conn *conn, uint8_t buttons, int16_t x, int16_t y, int8_t wheel,
	     void (*sent_cb)(struct bt_conn *conn, void *user_data));

/* ---- led.c ---- */
enum led_mode {
	LED_OFF,
	LED_PAIRING,      /* fast blink */
	LED_RECONNECTING, /* slow blink */
	LED_CONNECTED,    /* short solid flash */
	LED_LOW_BATTERY,
};
int led_init(void);
void led_set(enum led_mode mode);     /* asynchronous, callable from any thread */
void led_off_now(void);               /* synchronous, system work queue only */

#endif /* M240_APP_H_ */
