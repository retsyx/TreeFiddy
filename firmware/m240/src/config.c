/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Settings that can be changed at runtime over Bluetooth (host tool: treefiddy-config -list, -get,
 * -set).
 *
 * mouse.conf gives the defaults. A changed value is saved right away in the settings storage (NVS,
 * next to the bonds) as "m240/<name>" and overrides its default from then on, across restarts and
 * firmware updates; "restore defaults" deletes the saved values.
 *
 * Settings service, one characteristic, encrypted link only:
 *  - Read: format (1), option count, then per option: type (0 = on/off, 1 = number, 2 = button
 *    function: enum btn_fn, whose names the host tool knows), value, default, minimum, maximum
 *    (int16 LE each), name length + name, description length + description. The host tool lists
 *    and checks the options from this table, so adding an option of these types needs no host
 *    change. Keep the table under 512 bytes (ATT attribute limit).
 *  - Write: option index (uint8) + value (int16 LE) sets one option; 0xFF restores all defaults.
 *    With a password set, the key follows (CFG_KEY_LEN bytes).
 *
 * Password (none by default; host tool: -set-password, -remove-password), second characteristic:
 *  - Read: format (1), flags (bit 0: a password is set), seconds until keys are accepted again
 *    (uint8), salt (FICR DEVICEID, 8 bytes).
 *  - Write: 0x01 + current key (any value without a password) + new key sets or changes it,
 *    0x02 + key removes it, 0x03 + key only checks the key.
 * The host tool derives the key from the password and the salt (PBKDF2); the mouse stores and
 * compares only the key, as "m240/password". With a password set, every write that changes the
 * mouse must carry the key: the settings writes, these commands and the update command (update.c);
 * reads stay open. There is no unlocked state: all programs of all users of a computer share its
 * link to the mouse, so the key goes with each write. A wrong key makes the mouse refuse keys for
 * 1 s, doubling with each further wrong key up to 64 s (RAM only); a right one resets that.
 * Pairing a new host (main.c) removes the password: pairing needs the pairing button, which only
 * someone holding the mouse can press, so a forgotten password is never a dead end.
 * ATT errors: 0x80 key missing, 0x81 wrong key, 0x82 wait. All writes fit the default ATT MTU.
 *
 * The service has fixed handles from CFG_HANDLE on, after all other services in every build, and is
 * registered after the HID service: adding it left the existing handles unchanged (a host with a
 * stale GATT cache keeps a working mouse), and it does not move between debug and release builds,
 * which differ by the update service. BlueZ 5.82 dropped the HID service from its cache when the
 * cached copy of this service fell inside HID's new handle range (debug -> release switch).
 */
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <hal/nrf_ficr.h>

#include "app.h"

LOG_MODULE_REGISTER(config, LOG_LEVEL_INF);

#define CFG_UUID(n) BT_UUID_128_ENCODE(0xaacb0010 | (n), 0x7758, 0x4ab2, 0xa227, 0x5f29afbf6455)

#define CFG_HANDLE   0x0080 /* first handle of the service (release builds end at 0x0030) */
#define TABLE_FORMAT 1
#define CMD_DEFAULTS 0xff
#define KEY_PREFIX   "m240/"
#define NAME(i)      (opts[i].key + sizeof(KEY_PREFIX) - 1)

#define AUTH_FORMAT      1
#define PASSWORD_NAME    "password"
#define PASSWORD_BIT     BIT(CFG_COUNT) /* in save_mask / delete_mask */
#define ERR_KEY_MISSING  0x80
#define ERR_KEY_WRONG    0x81
#define ERR_KEY_WAIT     0x82
#define MAX_BACKOFF_LOG2 6 /* 64 s */

enum { AUTH_SET = 1, AUTH_REMOVE, AUTH_CHECK };

enum { TYPE_BOOL, TYPE_NUMBER, TYPE_BUTTON };

struct option {
	const char *key; /* KEY_PREFIX + name */
	const char *desc;
	uint8_t type;
	int16_t def, min, max;
};

#define BOOL_OPT(name, desc, kconfig) {KEY_PREFIX name, desc, TYPE_BOOL, IS_ENABLED(kconfig), 0, 1}
#define NUM_OPT(name, desc, def, min, max) {KEY_PREFIX name, desc, TYPE_NUMBER, def, min, max}
#define BUTTON_OPT(name, desc, def) {KEY_PREFIX name, desc, TYPE_BUTTON, def, 0, BTN_FN_COUNT - 1}

/* Defaults from mouse.conf (button functions as numbers from CMakeLists.txt); number ranges as in
 * Kconfig */
static const struct option opts[CFG_COUNT] = {
	[CFG_INVERT_X] = BOOL_OPT("invert_x", "Reverse horizontal cursor movement",
				  CONFIG_M240_SENSOR_INVERT_X),
	[CFG_INVERT_Y] = BOOL_OPT("invert_y", "Reverse vertical cursor movement",
				  CONFIG_M240_SENSOR_INVERT_Y),
	[CFG_SENSITIVITY] = NUM_OPT("sensitivity", "Cursor speed in % (100 = ~750 CPI)",
				    CONFIG_M240_SENSITIVITY_PERCENT, 10, 800),
	[CFG_LEFT_BUTTON] = BUTTON_OPT("left_button", "What the left button does",
				       M240_LEFT_BUTTON_FN),
	[CFG_RIGHT_BUTTON] = BUTTON_OPT("right_button", "What the right button does",
					M240_RIGHT_BUTTON_FN),
	[CFG_MIDDLE_BUTTON] = BUTTON_OPT("middle_button", "What the middle (wheel) button does",
					 M240_MIDDLE_BUTTON_FN),
	[CFG_WHEEL] = BOOL_OPT("wheel", "Scroll wheel enabled", CONFIG_M240_WHEEL),
	[CFG_WHEEL_INVERT] = BOOL_OPT("wheel_invert", "Reverse the scroll direction",
				      CONFIG_M240_WHEEL_INVERT),
	[CFG_WHEEL_MULTIPLIER] = NUM_OPT("wheel_multiplier", "Scroll steps per wheel notch",
					 CONFIG_M240_WHEEL_MULTIPLIER, 1, 10),
};

static int16_t values[CFG_COUNT];
static atomic_t save_mask;   /* options to save */
static atomic_t delete_mask; /* options whose saved value to delete (back to the default) */

static uint8_t pw_key[CFG_KEY_LEN];
static bool pw_set;
static uint8_t pw_failures;   /* wrong keys since the last right one */
static int64_t pw_retry_at;   /* uptime (ms) before which keys are refused */

static void save_fn(struct k_work *w);
static K_WORK_DEFINE(save_work, save_fn);

int cfg_get(enum cfg_id id)
{
	return values[id];
}

/* ------------------------------------------------------------------ storage */

static int cfg_load(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	if (strcmp(name, PASSWORD_NAME) == 0) {
		pw_set = len == sizeof(pw_key) &&
			 read_cb(cb_arg, pw_key, sizeof(pw_key)) == sizeof(pw_key);
		return 0;
	}
	for (int i = 0; i < CFG_COUNT; i++) {
		if (strcmp(name, NAME(i)) == 0) {
			int16_t v;

			if (len == sizeof(v) && read_cb(cb_arg, &v, sizeof(v)) == sizeof(v) &&
			    v >= opts[i].min && v <= opts[i].max) {
				values[i] = v;
			}
			break;
		}
	}
	return 0; /* unknown names (other firmware versions) are ignored */
}

SETTINGS_STATIC_HANDLER_DEFINE(m240_config, "m240", NULL, cfg_load, NULL, NULL);

/* Flash writes run here, not in the Bluetooth thread, so the write response goes out at once */
static void save_fn(struct k_work *w)
{
	atomic_val_t save = atomic_clear(&save_mask);
	atomic_val_t del = atomic_clear(&delete_mask);
	int err = 0;

	if (save & PASSWORD_BIT) {
		err = settings_save_one(KEY_PREFIX PASSWORD_NAME, pw_key, sizeof(pw_key));
	} else if (del & PASSWORD_BIT) {
		err = settings_delete(KEY_PREFIX PASSWORD_NAME);
	}
	if (err) {
		LOG_ERR("saving the password: %d", err);
	}
	for (int i = 0; i < CFG_COUNT; i++) {
		err = 0;
		if (save & BIT(i)) {
			err = settings_save_one(opts[i].key, &values[i], sizeof(values[i]));
		} else if (del & BIT(i)) {
			err = settings_delete(opts[i].key);
		}
		if (err) {
			LOG_ERR("saving %s: %d", opts[i].key, err);
		}
	}
}

/* ------------------------------------------------------------------ password */

int cfg_authorize(const uint8_t *key)
{
	if (!pw_set) {
		return 0;
	}
	if (!key) {
		return BT_GATT_ERR(ERR_KEY_MISSING);
	}

	int64_t now = k_uptime_get();
	uint8_t diff = 0;

	if (now < pw_retry_at) {
		return BT_GATT_ERR(ERR_KEY_WAIT);
	}
	for (int i = 0; i < CFG_KEY_LEN; i++) {
		diff |= key[i] ^ pw_key[i];
	}
	if (diff) {
		LOG_WRN("wrong password");
		pw_retry_at = now + (MSEC_PER_SEC << pw_failures);
		if (pw_failures < MAX_BACKOFF_LOG2) {
			pw_failures++;
		}
		return BT_GATT_ERR(ERR_KEY_WRONG);
	}
	pw_failures = 0;
	return 0;
}

static void save_password(bool set)
{
	pw_set = set;
	atomic_and(set ? &delete_mask : &save_mask, ~PASSWORD_BIT);
	atomic_or(set ? &save_mask : &delete_mask, PASSWORD_BIT);
	k_work_submit(&save_work);
}

void cfg_clear_password(void)
{
	pw_failures = 0;
	pw_retry_at = 0;
	if (pw_set) {
		LOG_INF("new host: password removed");
		save_password(false);
	}
}

static ssize_t read_auth(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			 uint16_t len, uint16_t offset)
{
	uint8_t st[11] = {AUTH_FORMAT, pw_set};
	int64_t wait = pw_retry_at - k_uptime_get();

	st[2] = wait > 0 ? (wait + MSEC_PER_SEC - 1) / MSEC_PER_SEC : 0;
	sys_put_le32(nrf_ficr_deviceid_get(NRF_FICR, 0), &st[3]);
	sys_put_le32(nrf_ficr_deviceid_get(NRF_FICR, 1), &st[7]);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, st, sizeof(st));
}

static ssize_t write_auth(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
			  uint16_t len, uint16_t offset, uint8_t flags)
{
	const uint8_t *p = buf;
	int err;

	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	if (len == 0 || p[0] < AUTH_SET || p[0] > AUTH_CHECK) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	if (len != 1 + CFG_KEY_LEN * (p[0] == AUTH_SET ? 2 : 1)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	err = cfg_authorize(&p[1]);
	if (err) {
		return err;
	}
	if (p[0] == AUTH_SET) {
		LOG_INF("password set");
		memcpy(pw_key, &p[1 + CFG_KEY_LEN], CFG_KEY_LEN);
		save_password(true);
	} else if (p[0] == AUTH_REMOVE && pw_set) {
		LOG_INF("password removed");
		save_password(false);
	}
	return len;
}

/* ------------------------------------------------------------------ service */

static void set_value(int i, int16_t v)
{
	values[i] = v;
	if (i == CFG_WHEEL) {
		wheel_set_enabled(v);
	} else if (opts[i].type == TYPE_BUTTON) {
		buttons_remap();
	}
}

/* Serialises the table, keeping only the bytes in [offset, offset + len) (long reads) */
struct table_out {
	uint8_t *buf;
	uint16_t len, offset, pos, n;
};

static void put(struct table_out *o, const void *data, size_t size)
{
	const uint8_t *d = data;

	for (size_t i = 0; i < size; i++, o->pos++) {
		if (o->pos >= o->offset && o->n < o->len) {
			o->buf[o->n++] = d[i];
		}
	}
}

static void put_u8(struct table_out *o, uint8_t v)
{
	put(o, &v, 1);
}

static void put_i16(struct table_out *o, int16_t v)
{
	uint8_t b[2];

	sys_put_le16(v, b);
	put(o, b, 2);
}

static void put_str(struct table_out *o, const char *s)
{
	size_t n = strlen(s);

	put_u8(o, n);
	put(o, s, n);
}

static ssize_t read_table(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			  uint16_t len, uint16_t offset)
{
	struct table_out o = {.buf = buf, .len = len, .offset = offset};

	put_u8(&o, TABLE_FORMAT);
	put_u8(&o, CFG_COUNT);
	for (int i = 0; i < CFG_COUNT; i++) {
		put_u8(&o, opts[i].type);
		put_i16(&o, values[i]);
		put_i16(&o, opts[i].def);
		put_i16(&o, opts[i].min);
		put_i16(&o, opts[i].max);
		put_str(&o, NAME(i));
		put_str(&o, opts[i].desc);
	}
	if (offset > o.pos) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	return o.n;
}

static ssize_t write_option(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			    const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	const uint8_t *p = buf;
	uint16_t n = len;
	int err;

	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	/* The key, if any, follows the command */
	if (n == 1 + CFG_KEY_LEN || n == 3 + CFG_KEY_LEN) {
		n -= CFG_KEY_LEN;
	}
	if (n != 3 && !(n == 1 && p[0] == CMD_DEFAULTS)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	err = cfg_authorize(n < len ? &p[n] : NULL);
	if (err) {
		return err;
	}
	if (n == 1) {
		LOG_INF("restoring default settings");
		for (int i = 0; i < CFG_COUNT; i++) {
			set_value(i, opts[i].def);
		}
		atomic_and(&save_mask, ~BIT_MASK(CFG_COUNT)); /* the password stays */
		atomic_or(&delete_mask, BIT_MASK(CFG_COUNT));
		k_work_submit(&save_work);
		return len;
	}

	int i = p[0];
	int16_t v = (int16_t)sys_get_le16(&p[1]);

	if (i >= CFG_COUNT || v < opts[i].min || v > opts[i].max) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	LOG_INF("%s = %d", NAME(i), v);
	set_value(i, v);
	atomic_and(&delete_mask, ~BIT(i));
	atomic_or(&save_mask, BIT(i));
	k_work_submit(&save_work);
	return len;
}

static struct bt_gatt_attr config_attrs[] = {
	BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(CFG_UUID(0))),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(CFG_UUID(1)),
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
			       read_table, write_option, NULL),
	/* Appended in 0.5.0: the handles above stay as they were */
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(CFG_UUID(2)),
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT,
			       read_auth, write_auth, NULL),
};
static struct bt_gatt_service config_svc = BT_GATT_SERVICE(config_attrs);

int config_init(void)
{
	int err;

	for (int i = 0; i < CFG_COUNT; i++) {
		values[i] = opts[i].def;
	}
	/* Before bt_enable() (which would initialise settings too): the input modules start with
	 * the saved values */
	err = settings_subsys_init();
	if (!err) {
		err = settings_load_subtree("m240");
	}

	for (size_t i = 0; i < ARRAY_SIZE(config_attrs); i++) {
		config_attrs[i].handle = CFG_HANDLE + i;
	}

	int reg = bt_gatt_service_register(&config_svc);

	return err ? err : reg;
}
