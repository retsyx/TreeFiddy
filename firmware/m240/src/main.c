/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Tree Fiddy - firmware for the Logitech M240 Silent (nRF52820, nRF Connect SDK / Zephyr).
 *
 * Behaviour
 *  - BLE HID mouse (HOGP) with 3 buttons, 16-bit motion and a scroll wheel.
 *  - One bonded host. With no bond, or after holding the pairing button for
 *    CONFIG_M240_PAIR_HOLD_MS, the mouse enters pairing mode (discoverable). A new bond
 *    replaces the old one. Outside pairing mode new pairings are rejected.
 *  - Advertises from a random static address of its own (Bluetooth identity MOUSE_ID). It stays
 *    the same for as long as a bond lasts; pairing mode replaces it together with the bond, so
 *    hosts paired earlier no longer recognise the mouse.
 *  - Reconnects to the bonded host with fast, then slower advertising; gives up after
 *    CONFIG_M240_ADV_RECONNECT_S and goes to deep sleep (System OFF).
 *  - While connected, deep sleep after CONFIG_M240_IDLE_SLEEP_S without input.
 *    Any button, sensor motion, or the wheel (from a 11 detent) wakes the mouse.
 *  - Reports are paced by the radio: at most MAX_INFLIGHT notifications are queued and
 *    motion keeps accumulating in between, so nothing is lost or delayed by queues.
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/drivers/watchdog.h>
#include <hal/nrf_power.h>

#include "app.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define DEVICE_NAME     CONFIG_BT_DEVICE_NAME
#define DEVICE_NAME_LEN (sizeof(DEVICE_NAME) - 1)

/* The identity the mouse advertises and bonds on (CONFIG_BT_ID_MAX=2). Identity 0 keeps the chip's
 * factory address and is not used: Zephyr cannot give it a new address (bt_id_reset refuses it). */
#define MOUSE_ID         1
#define MAX_INFLIGHT     2
#define REPORT_RETRY     K_MSEC(10)    /* resend after a failed notification (e.g. no buffer) */
#define SEC_TIMEOUT_S    15            /* reconnect mode: drop links that never encrypt */
#define ADV_FAST_S       CONFIG_M240_ADV_FAST_S        /* mouse.conf */
#define ADV_FAST_MIN     0x0020        /* 20 ms */
#define ADV_FAST_MAX     0x0030        /* 30 ms */
#define ADV_SLOW_MIN     0x00A0        /* 100 ms */
#define ADV_SLOW_MAX     0x00F0        /* 150 ms */
#define BATTERY_PERIOD   K_SECONDS(CONFIG_M240_BATTERY_PERIOD_S) /* mouse.conf */
#define LOW_BATTERY_PCT  CONFIG_M240_LOW_BATTERY_PCT            /* mouse.conf */
#define WDT_TIMEOUT_MS   20000         /* fed from the system work queue every WDT_FEED */
#define WDT_FEED         K_SECONDS(5)
/* Release builds: before starting this image, MCUboot waits 50 ms + BOOT_FIRMWARE_LOADER_DETECT_DELAY
 * (sysbuild/mcuboot/prj.conf) while the bottom button is held, so a press seen at boot is that old */
#define BOOT_BUTTON_WAIT_MS (IS_ENABLED(CONFIG_BOOTLOADER_MCUBOOT) ? 1050 : 0)

static const struct bt_data ad_pairing[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE, (CONFIG_BT_DEVICE_APPEARANCE >> 0) & 0xff,
		      (CONFIG_BT_DEVICE_APPEARANCE >> 8) & 0xff),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_HIDS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL)),
};

/* Not discoverable: only the bonded host (which knows our address) will connect */
static const struct bt_data ad_reconnect[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR),
	BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE, (CONFIG_BT_DEVICE_APPEARANCE >> 0) & 0xff,
		      (CONFIG_BT_DEVICE_APPEARANCE >> 8) & 0xff),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_HIDS_VAL)),
};

static const struct bt_data sd[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, DEVICE_NAME, DEVICE_NAME_LEN),
};

static struct bt_conn *cur_conn;
static bool secured;
static bool pairing_mode;
static bool adv_fast;
static bool adv_running;
/* Set on disconnect; the 'recycled' callback then restarts advertising. (Stopping
 * connectable advertising also recycles a connection object, so 'recycled' alone
 * must not restart advertising or it loops forever.) */
static bool adv_after_recycle;
/* Woke from deep sleep: reconnect without LED unless CONFIG_M240_LED_ON_WAKE (cleared when a
 * connection drops while awake, so later reconnect attempts are shown again). */
static bool quiet;
static bool battery_low;
static volatile bool sleeping;
static atomic_t inflight;

/* Report accumulators: only touched from the system work queue */
static int32_t acc_x, acc_y, acc_w;
static uint8_t sent_buttons;

static void report_work_fn(struct k_work *w);
static void report_retry_fn(struct k_work *w);
static void adv_work_fn(struct k_work *w);
static void adv_slow_fn(struct k_work *w);
static void adv_timeout_fn(struct k_work *w);
static void idle_fn(struct k_work *w);
static void sec_timeout_fn(struct k_work *w);
static void pair_hold_fn(struct k_work *w);
static void battery_fn(struct k_work *w);
static void sleep_fn(struct k_work *w);
static void wdt_feed_fn(struct k_work *w);

static K_WORK_DEFINE(report_work, report_work_fn);
static K_WORK_DEFINE(adv_work, adv_work_fn);
static K_WORK_DEFINE(sleep_work, sleep_fn);
static K_WORK_DELAYABLE_DEFINE(report_retry_work, report_retry_fn);
static K_WORK_DELAYABLE_DEFINE(adv_slow_work, adv_slow_fn);
static K_WORK_DELAYABLE_DEFINE(adv_timeout_work, adv_timeout_fn);
static K_WORK_DELAYABLE_DEFINE(idle_work, idle_fn);
static K_WORK_DELAYABLE_DEFINE(sec_timeout_work, sec_timeout_fn);
static K_WORK_DELAYABLE_DEFINE(pair_hold_work, pair_hold_fn);
static K_WORK_DELAYABLE_DEFINE(battery_work, battery_fn);
static K_WORK_DELAYABLE_DEFINE(wdt_work, wdt_feed_fn);

#if IS_ENABLED(CONFIG_M240_DEBUG_LOG)
volatile struct m240_stats m240_stats = {.magic = 0x54415453};
#endif

static const struct device *const wdt = DEVICE_DT_GET(DT_NODELABEL(wdt));
static int wdt_channel = -1;

/* ------------------------------------------------------------------ reports */

static void report_sent(struct bt_conn *conn, void *user_data)
{
	atomic_dec(&inflight);
	k_work_submit(&report_work);
}

static void report_work_fn(struct k_work *w)
{
	int16_t dx, dy;

	if (sensor_motion_pending() && sensor_read_motion(&dx, &dy)) {
		acc_x += dx;
		acc_y += dy;
	}
	acc_w += wheel_take_steps();
	uint8_t buttons = buttons_get();

	if (!cur_conn || !secured) {
		/* Nobody to report to: drop stale input */
		acc_x = acc_y = acc_w = 0;
		sent_buttons = buttons;
		return;
	}
	if (atomic_get(&inflight) >= MAX_INFLIGHT) {
		return; /* report_sent() resubmits */
	}
	if (!acc_x && !acc_y && !acc_w && buttons == sent_buttons) {
		return;
	}

	int lim = hid_max_delta();
	int16_t x = (int16_t)CLAMP(acc_x, -lim, lim);
	int16_t y = (int16_t)CLAMP(acc_y, -lim, lim);
	int8_t wv = (int8_t)CLAMP(acc_w, -127, 127);

	atomic_inc(&inflight);
	STAT_INC(reports);
	int err = hid_send(cur_conn, buttons, x, y, wv, report_sent);

	if (err) {
		atomic_dec(&inflight);
		if (err == -EACCES) {
			/* Host has not subscribed (yet) */
			acc_x = acc_y = acc_w = 0;
			sent_buttons = buttons;
		} else {
			/* e.g. no buffer free: nothing else may resubmit (a lost button release would
			 * leave the button held on the host), so try again shortly */
			LOG_WRN("hid_send: %d", err);
			k_work_schedule(&report_retry_work, REPORT_RETRY);
		}
		return;
	}
	acc_x -= x;
	acc_y -= y;
	acc_w -= wv;
	sent_buttons = buttons;

	/* Fill the pipeline if more is pending (a second report can ride the same event) */
	if ((acc_x || acc_y || acc_w || sensor_motion_pending()) &&
	    atomic_get(&inflight) < MAX_INFLIGHT) {
		k_work_submit(&report_work);
	}
}

static void report_retry_fn(struct k_work *w)
{
	k_work_submit(&report_work);
}

void app_input_event(void)
{
	if (sleeping) {
		return;
	}
	k_work_submit(&report_work);
	if (cur_conn) {
		STAT_INC(idle_resets);
		k_work_reschedule(&idle_work, K_SECONDS(CONFIG_M240_IDLE_SLEEP_S));
	} else if (!pairing_mode) {
		/* User is trying to use the mouse: keep trying to reach the host */
		k_work_reschedule(&adv_timeout_work, K_SECONDS(CONFIG_M240_ADV_RECONNECT_S));
	}
}

/* -------------------------------------------------------------- advertising */

static void adv_start(void)
{
	if (cur_conn || sleeping) {
		return;
	}

	struct bt_le_adv_param param = BT_LE_ADV_PARAM_INIT(
		BT_LE_ADV_OPT_CONN, adv_fast ? ADV_FAST_MIN : ADV_SLOW_MIN,
		adv_fast ? ADV_FAST_MAX : ADV_SLOW_MAX, NULL);
	int err;

	param.id = MOUSE_ID;
	if (adv_running) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	if (pairing_mode) {
		err = bt_le_adv_start(&param, ad_pairing, ARRAY_SIZE(ad_pairing), sd, ARRAY_SIZE(sd));
	} else {
		err = bt_le_adv_start(&param, ad_reconnect, ARRAY_SIZE(ad_reconnect), sd,
				      ARRAY_SIZE(sd));
	}
	if (err) {
		LOG_ERR("advertising failed: %d", err);
		return;
	}
	adv_running = true;
	LOG_INF("advertising: %s, %s", pairing_mode ? "pairing" : "reconnect",
		adv_fast ? "fast" : "slow");
	if (pairing_mode) {
		quiet = false; /* pairing is always user-initiated: show everything */
	}
	led_set(pairing_mode ? LED_PAIRING : (quiet ? LED_OFF : LED_RECONNECTING));
}

/* (Re)start an advertising session: fast phase, then slow, then give up */
static void adv_work_fn(struct k_work *w)
{
	if (cur_conn || sleeping) {
		return;
	}
	adv_fast = true;
	adv_start();
	k_work_reschedule(&adv_slow_work, K_SECONDS(ADV_FAST_S));
	k_work_reschedule(&adv_timeout_work, K_SECONDS(pairing_mode ? CONFIG_M240_ADV_PAIRING_S
								    : CONFIG_M240_ADV_RECONNECT_S));
}

static void adv_slow_fn(struct k_work *w)
{
	adv_fast = false;
	adv_start();
}

static void adv_timeout_fn(struct k_work *w)
{
	if (cur_conn) {
		return;
	}
	LOG_INF("advertising timeout");
	if (!IS_ENABLED(CONFIG_M240_DEEP_SLEEP)) {
		/* Stay reachable: keep advertising as before (pairing mode stays open), LED off */
		led_set(LED_OFF);
		return;
	}
	k_work_submit(&sleep_work);
}

/* ------------------------------------------------------------------ bonding */

static void count_bond(const struct bt_bond_info *info, void *user_data)
{
	(*(int *)user_data)++;
}

static int bond_count(void)
{
	int n = 0;

	bt_foreach_bond(MOUSE_ID, count_bond, &n);
	return n;
}

/* Create the mouse's identity on first boot; afterwards Zephyr keeps it in the settings with the
 * bond. Bonds on identity 0 come from firmware before 0.4.0, which advertised from it: they would
 * take the only key slot (CONFIG_BT_MAX_PAIRED=1 counts all identities) and block every new
 * pairing, so drop them. */
static void mouse_identity_init(void)
{
	size_t ids;

	bt_id_get(NULL, &ids);
	if (ids <= MOUSE_ID) {
		int err = bt_id_create(NULL, NULL);

		if (err != MOUSE_ID) {
			LOG_ERR("bt_id_create: %d", err);
		}
	}
	bt_unpair(BT_ID_DEFAULT, NULL);
}

static enum bt_security_err pairing_accept(struct bt_conn *conn,
					   const struct bt_conn_pairing_feat *const feat)
{
	if (pairing_mode) {
		return BT_SECURITY_ERR_SUCCESS;
	}
	LOG_WRN("pairing rejected: hold the pairing button %d s first",
		CONFIG_M240_PAIR_HOLD_MS / 1000);
	return BT_SECURITY_ERR_PAIR_NOT_ALLOWED;
}

static void pairing_complete(struct bt_conn *conn, bool bonded)
{
	LOG_INF("pairing complete (bonded=%d)", bonded);
	if (bonded) {
		pairing_mode = false;
		cfg_clear_password(); /* the old host's password does not carry over */
	}
}

static void pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	LOG_WRN("pairing failed: %d", reason);
}

static struct bt_conn_auth_cb auth_cb = {
	.pairing_accept = pairing_accept,
};

static struct bt_conn_auth_info_cb auth_info_cb = {
	.pairing_complete = pairing_complete,
	.pairing_failed = pairing_failed,
};

static void enter_pairing_mode(void)
{
	LOG_INF("pairing mode: forgetting previous host");
	pairing_mode = true;
	/* Forget the old host right away and move to a new address; otherwise the old host
	 * auto-reconnects as soon as we advertise and occupies the only connection slot, so the new
	 * host never gets to pair. Resetting the identity also unpairs it, which frees the only bond
	 * slot (CONFIG_BT_MAX_PAIRED=1) and drops a link to the old host. Zephyr refuses to reset an
	 * identity that an advertiser is using. */
	if (adv_running) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	int err = bt_id_reset(MOUSE_ID, NULL, NULL);

	if (err < 0) {
		LOG_ERR("bt_id_reset: %d", err);
		bt_unpair(MOUSE_ID, NULL); /* at least forget the old host */
	}
	if (cur_conn) {
		/* advertising restarts from disconnected() -> 'recycled' */
		bt_conn_disconnect(cur_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	} else {
		k_work_submit(&adv_work);
	}
}

static void pair_hold_fn(struct k_work *w)
{
	if (buttons_pair_pressed()) { /* still held: a release can race the timer */
		enter_pairing_mode();
	}
}

void app_pair_button(bool pressed)
{
	if (pressed) {
		k_work_reschedule(&pair_hold_work, K_MSEC(CONFIG_M240_PAIR_HOLD_MS));
	} else {
		k_work_cancel_delayable(&pair_hold_work);
	}
	app_input_event();
}

/* -------------------------------------------------------------- connection */

static void connected(struct bt_conn *conn, uint8_t err)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	if (err) {
		LOG_WRN("connection to %s failed: 0x%02x", addr, err);
		k_work_submit(&adv_work);
		return;
	}
	if (cur_conn) {
		bt_conn_disconnect(conn, BT_HCI_ERR_CONN_LIMIT_EXCEEDED);
		return;
	}
	LOG_INF("connected: %s", addr);
	adv_running = false; /* connectable advertising stops when a connection is made */
	cur_conn = bt_conn_ref(conn);
	secured = false;
	atomic_set(&inflight, 0);
	k_work_cancel_delayable(&adv_slow_work);
	k_work_cancel_delayable(&adv_timeout_work);
	hid_connected(conn);
	if (!pairing_mode) {
		k_work_reschedule(&sec_timeout_work, K_SECONDS(SEC_TIMEOUT_S));
	}
	k_work_reschedule(&idle_work, K_SECONDS(CONFIG_M240_IDLE_SLEEP_S));
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("disconnected (reason 0x%02x)", reason);
	if (conn != cur_conn) {
		return;
	}
	hid_disconnected(conn);
	bt_conn_unref(cur_conn);
	cur_conn = NULL;
	secured = false;
	atomic_set(&inflight, 0);
	k_work_cancel_delayable(&sec_timeout_work);
	k_work_cancel_delayable(&idle_work);
	if (sleeping) {
		k_work_submit(&sleep_work);
	} else {
		quiet = false; /* connection lost while awake: show the reconnect LED */
		adv_after_recycle = true;
	}
}

static void recycled(void)
{
	/* Connection object freed: now safe to start connectable advertising again */
	if (adv_after_recycle && !cur_conn && !sleeping) {
		adv_after_recycle = false;
		k_work_submit(&adv_work);
	}
}

static void security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
	if (err) {
		/* e.g. a host whose bond we no longer have: free the slot for someone else */
		LOG_WRN("security failed: level %d, err %d - disconnecting", level, err);
		bt_conn_disconnect(conn, BT_HCI_ERR_AUTH_FAIL);
		return;
	}
	LOG_INF("security level %d", level);
	if (level >= BT_SECURITY_L2) {
		secured = true;
		k_work_cancel_delayable(&sec_timeout_work);
		if (quiet) {
			led_set(LED_OFF);
		} else {
			led_set(battery_low ? LED_LOW_BATTERY : LED_CONNECTED);
		}
		k_work_submit(&report_work);
	}
}

static void le_param_updated(struct bt_conn *conn, uint16_t interval, uint16_t latency,
			     uint16_t timeout)
{
	LOG_INF("conn params: interval %u.%02u ms, latency %u, timeout %u ms",
		interval * 125 / 100, (interval * 125) % 100, latency, timeout * 10);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.security_changed = security_changed,
	.le_param_updated = le_param_updated,
};

static void sec_timeout_fn(struct k_work *w)
{
	if (cur_conn && !secured) {
		LOG_WRN("link not encrypted in time - disconnecting");
		bt_conn_disconnect(cur_conn, BT_HCI_ERR_AUTH_FAIL);
	}
}

/* ------------------------------------------------------------ power / sleep */

static void idle_fn(struct k_work *w)
{
	LOG_INF("idle for %d s", CONFIG_M240_IDLE_SLEEP_S);
	k_work_submit(&sleep_work);
}

static void sleep_fn(struct k_work *w)
{
	if (!IS_ENABLED(CONFIG_M240_DEEP_SLEEP)) {
		LOG_INF("deep sleep disabled - staying awake");
		return;
	}
	sleeping = true;
	k_work_cancel_delayable(&adv_slow_work);
	k_work_cancel_delayable(&adv_timeout_work);
	k_work_cancel_delayable(&battery_work);
	(void)bt_le_adv_stop();
	adv_running = false;
	if (cur_conn) {
		/* continue from disconnected() */
		bt_conn_disconnect(cur_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		return;
	}

	led_off_now();
	sensor_prepare_sleep();
	wheel_prepare_sleep();
	buttons_prepare_sleep();
	LOG_INF("entering System OFF");
	LOG_PANIC();
	sys_poweroff();
}

static void battery_fn(struct k_work *w)
{
	int mv = battery_measure_mv();
	uint8_t pct = battery_level_pct(mv);

	bt_bas_set_battery_level(pct);
	battery_low = (pct <= LOW_BATTERY_PCT); /* shown by the LED at the next connection */
	k_work_reschedule(&battery_work, BATTERY_PERIOD);
}

static void wdt_feed_fn(struct k_work *w)
{
	wdt_feed(wdt, wdt_channel);
	k_work_reschedule(&wdt_work, WDT_FEED);
}

static void watchdog_start(void)
{
	const struct wdt_timeout_cfg cfg = {
		.window = {.min = 0, .max = WDT_TIMEOUT_MS},
		.flags = WDT_FLAG_RESET_SOC,
	};

	if (!device_is_ready(wdt)) {
		LOG_ERR("watchdog not ready");
		return;
	}
	wdt_channel = wdt_install_timeout(wdt, &cfg);
	if (wdt_channel < 0 || wdt_setup(wdt, WDT_OPT_PAUSE_HALTED_BY_DBG)) {
		LOG_ERR("watchdog setup failed");
		return;
	}
	k_work_reschedule(&wdt_work, WDT_FEED);
}

/* --------------------------------------------------------------------- main */

int main(void)
{
	int err;
	uint32_t resetreas = nrf_power_resetreas_get(NRF_POWER);

	nrf_power_resetreas_clear(NRF_POWER, resetreas);
	LOG_INF("Tree Fiddy, reset reason 0x%08x%s%s", resetreas,
		(resetreas & NRF_POWER_RESETREAS_OFF_MASK) ? " (wake from System OFF)" : "",
		(resetreas & NRF_POWER_RESETREAS_DOG_MASK) ? " (WATCHDOG)" : "");
	watchdog_start();
	quiet = (resetreas & NRF_POWER_RESETREAS_OFF_MASK) && !IS_ENABLED(CONFIG_M240_LED_ON_WAKE);
	err = led_init();
	if (err) {
		LOG_ERR("led init: %d", err);
	}

	err = hid_init();
	if (err) {
		LOG_ERR("hid init: %d", err);
		return 0;
	}
	err = config_init(); /* after hid_init(): its service goes after the HID service */
	if (err) {
		LOG_ERR("config init: %d", err);
	}

	err = sensor_init();
	if (err) {
		LOG_ERR("sensor init: %d", err);
	}
	err = buttons_init();
	if (err) {
		LOG_ERR("buttons init: %d", err);
	}
	err = wheel_init();
	if (err) {
		LOG_ERR("wheel init: %d", err);
	}

	bt_conn_auth_cb_register(&auth_cb);
	bt_conn_auth_info_cb_register(&auth_info_cb);

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("bt_enable: %d", err);
		return 0;
	}
	settings_load_subtree("bt"); /* config_init() has loaded the "m240" settings already */
	mouse_identity_init();

	int bonds = bond_count();

	pairing_mode = (bonds == 0);
	LOG_INF("bluetooth ready, %d bond(s)%s", bonds, pairing_mode ? " -> pairing mode" : "");

	/* A press that woke the mouse was already down when buttons_init() read the buttons, so it
	 * gave no edge: time the pairing hold from here, less what MCUboot has waited for the bottom
	 * button */
	if (buttons_pair_pressed()) {
		int waited = buttons_bottom_pressed() ? BOOT_BUTTON_WAIT_MS : 0;

		k_work_reschedule(&pair_hold_work, K_MSEC(MAX(CONFIG_M240_PAIR_HOLD_MS - waited, 0)));
	}

	battery_fn(NULL);
	k_work_submit(&adv_work);

	if (IS_ENABLED(CONFIG_M240_SENSOR_DEBUG)) {
		while (1) {
			k_sleep(K_SECONDS(2));
			sensor_debug_dump();
		}
	}
	return 0;
}
