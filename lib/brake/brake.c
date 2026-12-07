#include <zephyr/sys/util.h>

#include <lart/brake.h>

float brake_bar_from_counts(float counts, float vdda_v)
{
	if (vdda_v < BRAKE_VDDA_MIN_V || vdda_v > BRAKE_VDDA_MAX_V) {
		vdda_v = BRAKE_VDDA_NOMINAL_V;
	}

	float pin_v = (counts - BRAKE_ZERO_COUNTS) * vdda_v / 4095.0f;
	float bar = pin_v / BRAKE_DIVIDER_RATIO / BRAKE_VOLTS_PER_BAR;

	return CLAMP(bar, 0.0f, BRAKE_MAX_BAR);
}
