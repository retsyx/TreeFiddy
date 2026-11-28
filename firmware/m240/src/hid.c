/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * HID over GATT (HOGP) mouse service, using the nRF Connect SDK HIDS library.
 * One input report (ID 1): 3 buttons + 16-bit X/Y + 8-bit wheel. Boot mouse protocol is
 * supported for BIOS/boot-loader hosts.
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/bluetooth/conn.h>
#include <bluetooth/services/hids.h>

#include "app.h"

LOG_MODULE_REGISTER(hid, LOG_LEVEL_INF);

#define REPORT_ID      1
#define REPORT_LEN     6 /* buttons, X lo/hi, Y lo/hi, wheel */
#define REPORT_IDX     0
#define HID_SPEC_1_11  0x0111

BT_HIDS_DEF(hids_obj, REPORT_LEN);

static bool boot_mode;

static const uint8_t report_map[] = {
	0x05, 0x01,       /* Usage Page (Generic Desktop) */
	0x09, 0x02,       /* Usage (Mouse) */
	0xA1, 0x01,       /* Collection (Application) */
	0x85, REPORT_ID,  /*   Report ID */
	0x09, 0x01,       /*   Usage (Pointer) */
	0xA1, 0x00,       /*   Collection (Physical) */
	0x05, 0x09,       /*     Usage Page (Buttons) */
	0x19, 0x01,       /*     Usage Minimum (1) */
	0x29, 0x03,       /*     Usage Maximum (3) */
	0x15, 0x00,       /*     Logical Minimum (0) */
	0x25, 0x01,       /*     Logical Maximum (1) */
	0x95, 0x03,       /*     Report Count (3) */
	0x75, 0x01,       /*     Report Size (1) */
	0x81, 0x02,       /*     Input (Data, Variable, Absolute) */
	0x95, 0x01,       /*     Report Count (1) */
	0x75, 0x05,       /*     Report Size (5) */
	0x81, 0x01,       /*     Input (Constant) - padding */
	0x05, 0x01,       /*     Usage Page (Generic Desktop) */
	0x09, 0x30,       /*     Usage (X) */
	0x09, 0x31,       /*     Usage (Y) */
	0x16, 0x01, 0x80, /*     Logical Minimum (-32767) */
	0x26, 0xFF, 0x7F, /*     Logical Maximum (32767) */
	0x75, 0x10,       /*     Report Size (16) */
	0x95, 0x02,       /*     Report Count (2) */
	0x81, 0x06,       /*     Input (Data, Variable, Relative) */
	0x09, 0x38,       /*     Usage (Wheel) */
	0x15, 0x81,       /*     Logical Minimum (-127) */
	0x25, 0x7F,       /*     Logical Maximum (127) */
	0x75, 0x08,       /*     Report Size (8) */
	0x95, 0x01,       /*     Report Count (1) */
	0x81, 0x06,       /*     Input (Data, Variable, Relative) */
	0xC0,             /*   End Collection */
	0xC0,             /* End Collection */
};

/* Only the (absolute) button byte is kept for GATT reads; deltas are not replayed */
static const uint8_t report_mask[] = {0x01};

static void pm_evt_handler(enum bt_hids_pm_evt evt, struct bt_conn *conn)
{
	boot_mode = (evt == BT_HIDS_PM_EVT_BOOT_MODE_ENTERED);
	LOG_INF("protocol mode: %s", boot_mode ? "boot" : "report");
}

static void notif_handler(enum bt_hids_notify_evt evt)
{
	LOG_INF("input report notifications %s",
		evt == BT_HIDS_CCCD_EVT_NOTIFY_ENABLED ? "enabled" : "disabled");
	if (evt == BT_HIDS_CCCD_EVT_NOTIFY_ENABLED) {
		app_input_event();
	}
}

int hid_init(void)
{
	struct bt_hids_init_param p = {0};
	struct bt_hids_inp_rep *rep = &p.inp_rep_group_init.reports[0];

	p.rep_map.data = report_map;
	p.rep_map.size = sizeof(report_map);
	p.info.bcd_hid = HID_SPEC_1_11;
	p.info.b_country_code = 0x00;
	p.info.flags = BT_HIDS_REMOTE_WAKE | BT_HIDS_NORMALLY_CONNECTABLE;

	rep->id = REPORT_ID;
	rep->size = REPORT_LEN;
	rep->rep_mask = report_mask;
	rep->handler = notif_handler;
	p.inp_rep_group_init.cnt = 1;

	p.is_mouse = true;
	p.pm_evt_handler = pm_evt_handler;
	p.boot_mouse_notif_handler = notif_handler;

	return bt_hids_init(&hids_obj, &p);
}

void hid_connected(struct bt_conn *conn)
{
	boot_mode = false;
	int err = bt_hids_connected(&hids_obj, conn);

	if (err) {
		LOG_ERR("bt_hids_connected: %d", err);
	}
}

void hid_disconnected(struct bt_conn *conn)
{
	bt_hids_disconnected(&hids_obj, conn);
}

int hid_max_delta(void)
{
	return boot_mode ? 127 : 32767;
}

int hid_send(struct bt_conn *conn, uint8_t buttons, int16_t x, int16_t y, int8_t wheel,
	     void (*sent_cb)(struct bt_conn *conn, void *user_data))
{
	if (boot_mode) {
		return bt_hids_boot_mouse_inp_rep_send(&hids_obj, conn, &buttons,
						       (int8_t)CLAMP(x, -127, 127),
						       (int8_t)CLAMP(y, -127, 127), sent_cb);
	}

	uint8_t rep[REPORT_LEN];

	rep[0] = buttons;
	sys_put_le16((uint16_t)x, &rep[1]);
	sys_put_le16((uint16_t)y, &rep[3]);
	rep[5] = (uint8_t)wheel;
	return bt_hids_inp_rep_send(&hids_obj, conn, REPORT_IDX, rep, sizeof(rep), sent_cb);
}
