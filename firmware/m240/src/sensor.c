/*
 * Optical sensor driver: PixArt PMW3610-family part (Product ID 0x4B, Revision 0x02 on this
 * board) on a bit-banged 3-wire SPI bus: NCS P0.20, SCLK P0.03, SDIO P0.02, MOTION P0.17.
 *
 * Protocol (verified on the hardware): SCLK idles high, host changes SDIO while SCLK is low,
 * the sensor samples on the rising edge, MSB first. First byte = address (bit 7 = 1 for write).
 * For a read the host releases SDIO after the address and the sensor drives 8 data bits.
 * Reading MOTION (0x02) latches DELTA_X_L/DELTA_Y_L/DELTA_XY_H (12-bit signed deltas).
 *
 * Bit-banging (instead of SPIM) because SDIO is a single bidirectional line.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <hal/nrf_gpio.h>

#include "app.h"

LOG_MODULE_REGISTER(sensor, LOG_LEVEL_INF);

#define PIN_NCS  DT_GPIO_PIN(ZEPHYR_USER, sensor_ncs_gpios)
#define PIN_SCLK DT_GPIO_PIN(ZEPHYR_USER, sensor_sclk_gpios)
#define PIN_SDIO DT_GPIO_PIN(ZEPHYR_USER, sensor_sdio_gpios)

static const struct gpio_dt_spec motion = GPIO_DT_SPEC_GET(ZEPHYR_USER, sensor_motion_gpios);
static struct gpio_callback motion_cb;

/* Registers (PMW3610 layout, confirmed by register dump + live motion test) */
#define REG_PRODUCT_ID  0x00
#define REG_REVISION_ID 0x01
#define REG_MOTION      0x02
#define REG_DELTA_X_L   0x03
#define REG_DELTA_Y_L   0x04
#define REG_DELTA_XY_H  0x05
#define REG_SQUAL       0x06
#define REG_SHUTTER_H   0x07
#define REG_SHUTTER_L   0x08

#define PRODUCT_ID_EXPECTED 0x4B
#define MOTION_MOT          BIT(7)

/* Timing (generous; verified working with 5-10 us turnaround) */
#define T_SRAD_US 6   /* address -> data turnaround for reads */
#define T_SRR_US  2   /* gap between transactions */

static bool present;

static inline void half_period(void)
{
	/* ~0.5 us; keeps SCLK around 1 MHz regardless of compiler optimisation */
	k_busy_wait(1);
}

static void tx_byte(uint8_t b)
{
	nrf_gpio_cfg_output(PIN_SDIO);
	for (int i = 7; i >= 0; i--) {
		nrf_gpio_pin_clear(PIN_SCLK);
		nrf_gpio_pin_write(PIN_SDIO, (b >> i) & 1);
		half_period();
		nrf_gpio_pin_set(PIN_SCLK);
		half_period();
	}
}

static uint8_t rx_byte(void)
{
	uint8_t v = 0;

	for (int i = 7; i >= 0; i--) {
		nrf_gpio_pin_clear(PIN_SCLK);
		half_period();
		nrf_gpio_pin_set(PIN_SCLK);
		v = (v << 1) | nrf_gpio_pin_read(PIN_SDIO);
		half_period();
	}
	return v;
}

static uint8_t reg_read(uint8_t reg)
{
	uint8_t v;

	nrf_gpio_pin_clear(PIN_NCS);
	tx_byte(reg & 0x7F);
	nrf_gpio_cfg_input(PIN_SDIO, NRF_GPIO_PIN_PULLUP); /* hand the line to the sensor */
	k_busy_wait(T_SRAD_US);
	v = rx_byte();
	nrf_gpio_pin_set(PIN_NCS);
	/* Sensor releases SDIO when NCS is high; drive it high so it never floats */
	nrf_gpio_pin_set(PIN_SDIO);
	nrf_gpio_cfg_output(PIN_SDIO);
	k_busy_wait(T_SRR_US);
	return v;
}

static inline int16_t s12(uint16_t v)
{
	return (v & 0x800) ? (int16_t)(v | 0xF000) : (int16_t)v;
}

bool sensor_motion_pending(void)
{
	return present && gpio_pin_get_dt(&motion) == 1;
}

bool sensor_read_motion(int16_t *dx, int16_t *dy)
{
	if (!present) {
		return false;
	}

	uint8_t mot = reg_read(REG_MOTION);

	if (!(mot & MOTION_MOT)) {
		STAT_INC(motion_empty);
		return false;
	}
	STAT_INC(motion_reads);

	uint8_t xl = reg_read(REG_DELTA_X_L);
	uint8_t yl = reg_read(REG_DELTA_Y_L);
	uint8_t xyh = reg_read(REG_DELTA_XY_H);
	int32_t nx = s12(((uint16_t)(xyh & 0xF0) << 4) | xl);
	int32_t ny = s12(((uint16_t)(xyh & 0x0F) << 8) | yl);
	int32_t x, y;

	/* Orientation (mouse.conf: CONFIG_M240_SENSOR_ROTATION / _INVERT_X / _INVERT_Y) */
	switch (CONFIG_M240_SENSOR_ROTATION) {
	case 90:
		x = ny;
		y = -nx;
		break;
	case 180:
		x = -nx;
		y = -ny;
		break;
	case 270:
		x = -ny;
		y = nx;
		break;
	default:
		x = nx;
		y = ny;
		break;
	}
	if (IS_ENABLED(CONFIG_M240_SENSOR_INVERT_X)) {
		x = -x;
	}
	if (IS_ENABLED(CONFIG_M240_SENSOR_INVERT_Y)) {
		y = -y;
	}

	/* Sensitivity (mouse.conf: CONFIG_M240_SENSITIVITY_PERCENT); fractional counts carry over */
	if (CONFIG_M240_SENSITIVITY_PERCENT != 100) {
		static int32_t rem_x, rem_y;

		x = x * CONFIG_M240_SENSITIVITY_PERCENT + rem_x;
		y = y * CONFIG_M240_SENSITIVITY_PERCENT + rem_y;
		rem_x = x % 100;
		rem_y = y % 100;
		x /= 100;
		y /= 100;
	}
	*dx = (int16_t)CLAMP(x, INT16_MIN, INT16_MAX);
	*dy = (int16_t)CLAMP(y, INT16_MIN, INT16_MAX);
	return true;
}

static void motion_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	STAT_INC(motion_irq);
	app_input_event();
}

void sensor_debug_dump(void)
{
	uint8_t r[9];

	for (int i = 0; i < 9; i++) {
		r[i] = reg_read(i);
	}
	LOG_INF("pid=%02x rev=%02x mot=%02x squal=%u shutter=%u MOTIONpin=%d", r[0], r[1], r[2],
		r[6], (r[7] << 8) | r[8], gpio_pin_get_dt(&motion));
}

void sensor_prepare_sleep(void)
{
	int16_t dx, dy;

	/* Drain pending motion so MOTION de-asserts; the next movement then produces a
	 * fresh edge that wakes the chip from System OFF (MOTION pin has SENSE armed). */
	for (int i = 0; i < 4 && sensor_read_motion(&dx, &dy); i++) {
	}
}

int sensor_init(void)
{
	int err;

	nrf_gpio_pin_set(PIN_NCS);
	nrf_gpio_cfg_output(PIN_NCS);
	nrf_gpio_pin_set(PIN_SCLK);
	nrf_gpio_cfg_output(PIN_SCLK);
	nrf_gpio_pin_set(PIN_SDIO);
	nrf_gpio_cfg_output(PIN_SDIO);
	k_busy_wait(50);

	uint8_t pid = reg_read(REG_PRODUCT_ID);
	uint8_t rev = reg_read(REG_REVISION_ID);

	present = (pid == PRODUCT_ID_EXPECTED);
	LOG_INF("optical sensor: product id 0x%02x rev 0x%02x %s", pid, rev,
		present ? "" : "(UNEXPECTED - sensor disabled)");
	if (!present) {
		return -ENODEV;
	}

	/* Discard anything accumulated before boot */
	int16_t dx, dy;

	(void)sensor_read_motion(&dx, &dy);

	if (!gpio_is_ready_dt(&motion)) {
		return -ENODEV;
	}
	err = gpio_pin_configure_dt(&motion, GPIO_INPUT);
	if (err) {
		return err;
	}
	gpio_init_callback(&motion_cb, motion_isr, BIT(motion.pin));
	err = gpio_add_callback_dt(&motion, &motion_cb);
	if (err) {
		return err;
	}
	return gpio_pin_interrupt_configure_dt(&motion, GPIO_INT_EDGE_TO_ACTIVE);
}
