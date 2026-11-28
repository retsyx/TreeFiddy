/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Battery: the AA cell is wired to AIN2 (P0.04). The nRF52820 has no SAADC, so the voltage
 * is measured with the COMP comparator in single-ended mode against the internal 1.8 V
 * reference, binary-searching the 6-bit threshold (VTH = (TH+1)/64 * VREF, ~28 mV steps).
 * Measured on the bench: ~1.54 V with a fresh cell (1V8 and VDD references agreed).
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <hal/nrf_comp.h>

#include "app.h"

LOG_MODULE_REGISTER(battery, LOG_LEVEL_INF);

#define BATTERY_AIN DT_PROP(ZEPHYR_USER, battery_ain)
#define VREF_MV     1800

static bool comp_above(uint8_t th)
{
	nrf_comp_th_t thr = { .th_down = th, .th_up = th };

	nrf_comp_th_set(NRF_COMP, thr);
	nrf_comp_event_clear(NRF_COMP, NRF_COMP_EVENT_READY);
	nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_START);
	for (int i = 0; i < 1000 && !nrf_comp_event_check(NRF_COMP, NRF_COMP_EVENT_READY); i++) {
		k_busy_wait(1);
	}
	nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_SAMPLE);
	k_busy_wait(2);
	bool above = nrf_comp_result_get(NRF_COMP) != 0; /* RESULT: 1 = input above threshold */

	nrf_comp_task_trigger(NRF_COMP, NRF_COMP_TASK_STOP);
	return above;
}

int battery_measure_mv(void)
{
	nrf_comp_main_mode_set(NRF_COMP, NRF_COMP_MAIN_MODE_SE);
	nrf_comp_speed_mode_set(NRF_COMP, NRF_COMP_SP_MODE_LOW);
	nrf_comp_hysteresis_set(NRF_COMP, NRF_COMP_HYST_NO_HYST);
	nrf_comp_ref_set(NRF_COMP, NRF_COMP_REF_INT_1V8);
	nrf_comp_input_select(NRF_COMP, (nrf_comp_input_t)BATTERY_AIN);
	nrf_comp_enable(NRF_COMP);

	/* Find the highest threshold the input is still above */
	int lo = -1, hi = 63;

	while (lo < hi) {
		int mid = (lo + hi + 1) / 2;

		if (comp_above((uint8_t)mid)) {
			lo = mid;
		} else {
			hi = mid - 1;
		}
	}
	nrf_comp_disable(NRF_COMP);

	/* Input is between thresholds lo and lo+1 -> report the midpoint */
	int mv = ((2 * lo + 3) * VREF_MV) / 128;

	LOG_INF("battery %d mV (th=%d)", mv, lo);
	return mv;
}

uint8_t battery_level_pct(int mv)
{
	/* Rough single-AA curve (alkaline under light load; NiMH reads ~50-70%) */
	static const struct {
		int mv;
		uint8_t pct;
	} curve[] = {
		{1500, 100}, {1450, 90}, {1400, 80}, {1350, 70}, {1300, 60}, {1250, 50},
		{1200, 40},  {1150, 30}, {1100, 20}, {1050, 10}, {1000, 5},  {950, 0},
	};

	if (mv < 0) {
		return 100;
	}
	for (size_t i = 0; i < ARRAY_SIZE(curve); i++) {
		if (mv >= curve[i].mv) {
			if (i == 0) {
				return 100;
			}
			/* linear interpolation between curve[i] and curve[i-1] */
			int span = curve[i - 1].mv - curve[i].mv;

			return curve[i].pct + (curve[i - 1].pct - curve[i].pct) * (mv - curve[i].mv) / span;
		}
	}
	return 0;
}
