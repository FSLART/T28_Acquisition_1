#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>

#include "analog.h"

/* 16 sweeps of 3 channels at (480 + 12) cycles / 24 MHz = about 1 ms per read */
#define SWEEPS 16

enum { CH_APPS1, CH_APPS2, CH_BRAKE, CH_COUNT };

#define ADC_SPEC(node, prop, idx) ADC_DT_SPEC_GET_BY_IDX(node, idx),
static const struct adc_dt_spec channels[] = {
	DT_FOREACH_PROP_ELEM(DT_PATH(zephyr_user), io_channels, ADC_SPEC)
};
BUILD_ASSERT(ARRAY_SIZE(channels) == CH_COUNT, "overlay must list APPS1, APPS2, brake");

static const struct device *const vref = DEVICE_DT_GET(DT_NODELABEL(vref));
static const struct device *const die_temp = DEVICE_DT_GET(DT_NODELABEL(die_temp));

/* filled by DMA: one row per sweep, columns in ascending ADC channel number */
static uint16_t samples[SWEEPS][CH_COUNT];

int analog_init(void)
{
	for (size_t i = 0; i < CH_COUNT; i++) {
		if (!adc_is_ready_dt(&channels[i])) {
			return -ENODEV;
		}
		int err = adc_channel_setup_dt(&channels[i]);

		if (err < 0) {
			return err;
		}
	}

	return device_is_ready(vref) && device_is_ready(die_temp) ? 0 : -ENODEV;
}

static float average(int column)
{
	uint32_t sum = 0;

	for (int i = 0; i < SWEEPS; i++) {
		sum += samples[i][column];
	}

	return (float)sum / SWEEPS;
}

static float read_sensor(const struct device *dev, enum sensor_channel chan)
{
	struct sensor_value value;

	if (sensor_sample_fetch(dev) < 0 || sensor_channel_get(dev, chan, &value) < 0) {
		return 0.0f;
	}

	return sensor_value_to_float(&value);
}

int analog_read(struct analog_reading *out)
{
	static const struct adc_sequence_options options = {.extra_samplings = SWEEPS - 1};
	struct adc_sequence sequence = {
		.options = &options,
		.buffer = samples,
		.buffer_size = sizeof(samples),
	};
	int err = adc_sequence_init_dt(&channels[0], &sequence);

	if (err < 0) {
		return err;
	}
	for (size_t i = 1; i < CH_COUNT; i++) {
		sequence.channels |= BIT(channels[i].channel_id);
	}

	/* sleeps until DMA has filled the buffer; if it never does, the watchdog resets us */
	err = adc_read_dt(&channels[0], &sequence);
	if (err < 0) {
		return err;
	}

	out->apps1_counts = average(CH_APPS1);
	out->apps2_counts = average(CH_APPS2);
	out->brake_counts = average(CH_BRAKE);
	out->vdda_v = read_sensor(vref, SENSOR_CHAN_VOLTAGE);

	return 0;
}

float analog_mcu_temp_c(void)
{
	return read_sensor(die_temp, SENSOR_CHAN_DIE_TEMP);
}
