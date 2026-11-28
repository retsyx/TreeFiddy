/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Tree Fiddy updater - MCUboot's BLE firmware loader for the Logitech M240 (slot1_partition).
 *
 * MCUboot starts this image instead of the mouse firmware when the mouse firmware asks for it (the host
 * tool's "start update" command), when the bottom button is held while the battery goes in, or when
 * slot0 holds no valid image. It then:
 *  - advertises as "Tree Fiddy Update XXXX" (XXXX = the ID the mouse firmware reports to the host tool)
 *    from its own static address, so hosts never confuse it with the bonded mouse; no pairing;
 *  - serves the MCUmgr SMP service: image upload (written straight into slot0) and reset;
 *  - LED: double blink while waiting, steady while connected;
 *  - powers off (System OFF, any button wakes the mouse) after IDLE_TIMEOUT without a connection,
 *    and drops connections after CONN_TIMEOUT;
 *  - keeps the mouse firmware's hardware watchdog fed (it survives the reset into this image), or
 *    starts the same watchdog if it is not running.
 */
#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/mgmt/mcumgr/transport/smp_bt.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/poweroff.h>
#include <hal/nrf_ficr.h>
#include <hal/nrf_gpio.h>
#include <hal/nrf_wdt.h>

#define ZEPHYR_USER DT_PATH(zephyr_user)

#define IDLE_TIMEOUT K_MINUTES(5)
#define CONN_TIMEOUT K_MINUTES(10)

/* Same watchdog as the mouse firmware (src/main.c there): 20 s, channel 0, paused under a debugger */
#define WDT_TIMEOUT_S 20
#define WDT_FEED      K_SECONDS(5)

/* LED drive waveform, as the mouse firmware's defaults (mouse.conf): 25 kHz, 50 % */
#define LED_PERIOD_NS 40000U
#define LED_PULSE_NS  20000U

static const struct gpio_dt_spec led_en = GPIO_DT_SPEC_GET(ZEPHYR_USER, led_enable_gpios);
static const struct pwm_dt_spec led_drv = PWM_DT_SPEC_GET(ZEPHYR_USER);

/* Wake sources for System OFF */
static const struct gpio_dt_spec buttons[] = {
	GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_left_gpios),
	GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_right_gpios),
	GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_middle_gpios),
	GPIO_DT_SPEC_GET(ZEPHYR_USER, btn_pair_gpios),
};

/* Advertised and GAP name: CONFIG_BT_DEVICE_NAME + " XXXX" (hex ID filled in by main) */
static char name[] = CONFIG_BT_DEVICE_NAME " XXXX";
static struct bt_conn *cur_conn;

static void led_fn(struct k_work *w);
static void idle_fn(struct k_work *w);
static void conn_limit_fn(struct k_work *w);
static void wdt_fn(struct k_work *w);
static void adv_fn(struct k_work *w);

static K_WORK_DELAYABLE_DEFINE(led_work, led_fn);
static K_WORK_DELAYABLE_DEFINE(idle_work, idle_fn);
static K_WORK_DELAYABLE_DEFINE(conn_limit_work, conn_limit_fn);
static K_WORK_DELAYABLE_DEFINE(wdt_work, wdt_fn);
static K_WORK_DEFINE(adv_work, adv_fn);

/* ------------------------------------------------------------------- watchdog */

static void wdt_feed(void)
{
	for (int ch = 0; ch < NRF_WDT_CHANNEL_NUMBER; ch++) {
		if (nrf_wdt_reload_request_enable_check(NRF_WDT, NRF_WDT_RR0 + ch)) {
			nrf_wdt_reload_request_set(NRF_WDT, NRF_WDT_RR0 + ch);
		}
	}
}

static void wdt_fn(struct k_work *w)
{
	wdt_feed();
	k_work_reschedule(&wdt_work, WDT_FEED);
}

static void wdt_start(void)
{
	if (!nrf_wdt_started_check(NRF_WDT)) {
		nrf_wdt_behaviour_set(NRF_WDT, NRF_WDT_BEHAVIOUR_RUN_SLEEP_MASK);
		nrf_wdt_reload_value_set(NRF_WDT, WDT_TIMEOUT_S * 32768U);
		nrf_wdt_reload_request_enable(NRF_WDT, NRF_WDT_RR0);
		nrf_wdt_task_trigger(NRF_WDT, NRF_WDT_TASK_START);
	}
	wdt_fn(NULL);
}

/* ------------------------------------------------------------------------ LED */

enum led_mode { LED_DARK, LED_WAITING, LED_CONNECTED };

static bool led_ok;
static enum led_mode led_mode;
static int led_step;

static void led_hw(bool on)
{
	if (led_ok) {
		gpio_pin_set_dt(&led_en, on);
		pwm_set_dt(&led_drv, LED_PERIOD_NS, on ? LED_PULSE_NS : 0);
	}
}

static void led_fn(struct k_work *w)
{
	/* Waiting: on 80, off 150, on 80, off 1200 ms */
	static const uint16_t waiting_ms[] = {80, 150, 80, 1200};

	switch (led_mode) {
	case LED_WAITING:
		led_hw(!(led_step & 1));
		k_work_reschedule(&led_work, K_MSEC(waiting_ms[led_step]));
		led_step = (led_step + 1) % ARRAY_SIZE(waiting_ms);
		break;
	case LED_CONNECTED:
		led_hw(true);
		break;
	default:
		led_hw(false);
		break;
	}
}

static void led_set(enum led_mode mode)
{
	led_mode = mode;
	led_step = 0;
	k_work_reschedule(&led_work, K_NO_WAIT);
}

/* ---------------------------------------------------------------- advertising */

/* The name (with the ID the host tool looks for) goes in the advertising packet itself, so passive
 * scanners see it too; the SMP service UUID follows in the scan response. */
static const struct bt_data sd[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, SMP_BT_SVC_UUID_VAL),
};

static void adv_fn(struct k_work *w)
{
	const struct bt_data ad[] = {
		BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
		BT_DATA(BT_DATA_NAME_COMPLETE, name, sizeof(name) - 1),
	};

	if (cur_conn) {
		return;
	}
	(void)bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, BT_GAP_ADV_FAST_INT_MIN_1,
					      BT_GAP_ADV_FAST_INT_MAX_1, NULL),
			      ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
}

/* ----------------------------------------------------------------- connection */

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		k_work_submit(&adv_work);
		return;
	}
	cur_conn = bt_conn_ref(conn);
	k_work_cancel_delayable(&idle_work);
	k_work_reschedule(&conn_limit_work, CONN_TIMEOUT);
	led_set(LED_CONNECTED);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (conn != cur_conn) {
		return;
	}
	bt_conn_unref(cur_conn);
	cur_conn = NULL;
	k_work_cancel_delayable(&conn_limit_work);
	k_work_reschedule(&idle_work, IDLE_TIMEOUT);
	led_set(LED_WAITING);
}

static void recycled(void)
{
	k_work_submit(&adv_work);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
};

static void conn_limit_fn(struct k_work *w)
{
	if (cur_conn) {
		bt_conn_disconnect(cur_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	}
}

static void idle_fn(struct k_work *w)
{
	if (cur_conn) {
		return;
	}
	(void)bt_le_adv_stop();
	led_hw(false);
	for (int i = 0; i < ARRAY_SIZE(buttons); i++) {
		nrf_gpio_cfg_sense_input(buttons[i].pin, NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);
	}
	sys_poweroff();
}

/* ----------------------------------------------------------------------- main */

/* The ID the mouse firmware reports in its update service (firmware/m240/src/update.c) */
static uint16_t updater_id(void)
{
	return (uint16_t)nrf_ficr_deviceid_get(NRF_FICR, 0);
}

/* The chip's factory static address (the mouse's identity) with the low byte inverted */
static int identity_create(void)
{
	bt_addr_le_t addr = {.type = BT_ADDR_LE_RANDOM};

	sys_put_le32(nrf_ficr_deviceaddr_get(NRF_FICR, 0), &addr.a.val[0]);
	sys_put_le16((uint16_t)nrf_ficr_deviceaddr_get(NRF_FICR, 1), &addr.a.val[4]);
	addr.a.val[0] ^= 0xff;
	BT_ADDR_SET_STATIC(&addr.a);
	return bt_id_create(&addr, NULL);
}

int main(void)
{
	wdt_start();

	led_ok = gpio_is_ready_dt(&led_en) && pwm_is_ready_dt(&led_drv) &&
		 gpio_pin_configure_dt(&led_en, GPIO_OUTPUT_INACTIVE) == 0;
	led_set(LED_WAITING);

	uint16_t id = updater_id();

	for (int i = 0; i < 4; i++) {
		name[sizeof(name) - 2 - i] = "0123456789ABCDEF"[(id >> (4 * i)) & 0xf];
	}
	if (identity_create() < 0 || bt_enable(NULL) || bt_set_name(name)) {
		/* Nothing useful left to do: let the idle timeout power the mouse off */
		k_work_reschedule(&idle_work, IDLE_TIMEOUT);
		return 0;
	}
	k_work_submit(&adv_work);
	k_work_reschedule(&idle_work, IDLE_TIMEOUT);
	return 0;
}
