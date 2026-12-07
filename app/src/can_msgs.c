#include <autonomous_t26.h>
#include <powertrain_t26.h>

#include "can_bus.h"
#include "can_msgs.h"

void can_msgs_send_apps(float apps1_counts, float apps2_counts)
{
	/* the VCU does the pedal scaling and plausibility: send counts, not percent */
	const struct powertrain_t26_apps_adc_raw_t msg = {
		.apps1_raw = powertrain_t26_apps_adc_raw_apps1_raw_encode(apps1_counts),
		.apps2_raw = powertrain_t26_apps_adc_raw_apps2_raw_encode(apps2_counts),
	};
	uint8_t data[8];
	int len = powertrain_t26_apps_adc_raw_pack(data, &msg, sizeof(data));

	if (len > 0) {
		can_bus_send(CAN_POWERTRAIN, POWERTRAIN_T26_APPS_ADC_RAW_FRAME_ID, data, len);
	}
}

void can_msgs_send_aqt1(float brake_bar, bool res, bool bots)
{
	const struct autonomous_t26_aqt1_t msg = {
		.frt_brk_press = autonomous_t26_aqt1_frt_brk_press_encode(brake_bar),
		.res = res,
		.bots = bots,
	};
	uint8_t data[8];
	int len = autonomous_t26_aqt1_pack(data, &msg, sizeof(data));

	if (len > 0) {
		can_bus_send(CAN_AUTONOMOUS, AUTONOMOUS_T26_AQT1_FRAME_ID, data, len);
	}
}
