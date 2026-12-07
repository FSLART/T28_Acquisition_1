#include <zephyr/ztest.h>

#include <lart/brake.h>

/* counts the ADC reads for a given pressure at VDDA = 3.3 V */
static float counts_for(float bar)
{
	return BRAKE_ZERO_COUNTS +
	       bar * BRAKE_VOLTS_PER_BAR * BRAKE_DIVIDER_RATIO / 3.3f * 4095.0f;
}

ZTEST(brake, test_zero_and_midrange)
{
	zassert_within(brake_bar_from_counts(BRAKE_ZERO_COUNTS, 3.3f), 0.0f, 0.01f);
	zassert_within(brake_bar_from_counts(2144.3f, 3.3f), 70.0f, 0.1f);
	zassert_within(brake_bar_from_counts(counts_for(140.0f), 3.3f), 140.0f, 0.01f);
}

ZTEST(brake, test_clamped_to_sensor_range)
{
	zassert_equal(brake_bar_from_counts(0.0f, 3.3f), 0.0f);
	zassert_equal(brake_bar_from_counts(4095.0f, 3.3f), BRAKE_MAX_BAR);
}

ZTEST(brake, test_bad_vdda_uses_nominal)
{
	const float nominal = brake_bar_from_counts(counts_for(50.0f), 3.3f);

	zassert_equal(brake_bar_from_counts(counts_for(50.0f), 0.0f), nominal);
	zassert_equal(brake_bar_from_counts(counts_for(50.0f), 5.0f), nominal);
}

ZTEST_SUITE(brake, NULL, NULL, NULL, NULL, NULL);
