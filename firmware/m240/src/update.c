/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Firmware update control service (release builds, which run under MCUboot).
 *
 * The host tool (host/, treefiddy-config -info / -update) reaches this service over the existing
 * bonded, encrypted link:
 *  - Info (read): format (1), firmware version major / minor / patch, updater ID (uint16 LE).
 *    The updater advertises as "Tree Fiddy Update %04X" with that ID (firmware/updater).
 *  - Control (write): 0x01 = restart into the updater. The mouse disconnects, sets the retained
 *    boot mode and reboots; MCUboot then starts the updater instead of this firmware. With a
 *    password set (config.c), its key follows the command.
 * Both require encryption, so only the bonded host can use them.
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/retention/bootmode.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/reboot.h>
#include <hal/nrf_ficr.h>
#include <app_version.h>

#include "app.h"

LOG_MODULE_REGISTER(update, LOG_LEVEL_INF);

#define UPDATE_UUID(n) BT_UUID_128_ENCODE(0xaacb0000 | (n), 0x7758, 0x4ab2, 0xa227, 0x5f29afbf6455)

#define INFO_FORMAT       1
#define CMD_ENTER_UPDATER 0x01

static struct bt_conn *update_conn;

static void disconnect_fn(struct k_work *w);
static void reboot_fn(struct k_work *w);
static K_WORK_DELAYABLE_DEFINE(disconnect_work, disconnect_fn);
static K_WORK_DELAYABLE_DEFINE(reboot_work, reboot_fn);

static ssize_t read_info(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
			 uint16_t len, uint16_t offset)
{
	uint8_t info[6] = {INFO_FORMAT, APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_PATCHLEVEL};

	/* Same derivation as the updater's name suffix (firmware/updater/src/main.c) */
	sys_put_le16((uint16_t)nrf_ficr_deviceid_get(NRF_FICR, 0), &info[4]);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, info, sizeof(info));
}

static ssize_t write_control(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			     const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	const uint8_t *p = buf;

	if (offset != 0 || (len != 1 && len != 1 + CFG_KEY_LEN)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (p[0] != CMD_ENTER_UPDATER) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}

	int err = cfg_authorize(len > 1 ? &p[1] : NULL);

	if (err) {
		return err;
	}
	if (!update_conn) {
		LOG_INF("update requested: restarting into the updater");
		update_conn = bt_conn_ref(conn);
		/* Give the write response time to reach the host first */
		k_work_reschedule(&disconnect_work, K_MSEC(200));
	}
	return len;
}

BT_GATT_SERVICE_DEFINE(update_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(UPDATE_UUID(1))),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UPDATE_UUID(2)), BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ_ENCRYPT, read_info, NULL, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UPDATE_UUID(3)), BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_WRITE_ENCRYPT, NULL, write_control, NULL),
);

static void reboot_fn(struct k_work *w)
{
	int err = bootmode_set(BOOT_MODE_TYPE_BOOTLOADER);

	if (err) {
		LOG_ERR("bootmode_set: %d", err);
	}
	LOG_PANIC();
	sys_reboot(SYS_REBOOT_WARM);
}

static void disconnect_fn(struct k_work *w)
{
	/* Reboot from disconnected(); the timeout covers a link that never reports it */
	if (bt_conn_disconnect(update_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN)) {
		k_work_reschedule(&reboot_work, K_NO_WAIT);
	} else {
		k_work_reschedule(&reboot_work, K_SECONDS(2));
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (update_conn && conn == update_conn) {
		k_work_reschedule(&reboot_work, K_NO_WAIT);
	}
}

BT_CONN_CB_DEFINE(update_conn_callbacks) = {
	.disconnected = disconnected,
};
