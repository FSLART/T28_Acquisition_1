/*
 * LART T28 Acquisition 1
 *   every  10 ms: feed watchdog, read inputs, send APPS_ADC_Raw and AQT1
 *   every 100 ms: toggle heartbeat LED, check the CAN buses
 *   every 500 ms: print the values on the console
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <lart/brake.h>

#include "analog.h"
#include "can_bus.h"
#include "can_msgs.h"

LOG_MODULE_REGISTER(acq1, LOG_LEVEL_INF);

#define TICK_MS             10
#define WATCHDOG_TIMEOUT_MS 2000

/* latest values of the whole board: add "acq1" to the debugger watch window */
struct {
	struct analog_reading analog;
	float brake_bar;
	bool res;
	bool bots;
} acq1;

static const struct gpio_dt_spec heartbeat = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec res_in = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), res_gpios);
static const struct gpio_dt_spec bots_in = GPIO_DT_SPEC_GET(DT_PATH(zephyr_user), bots_gpios);
static const struct device *const watchdog = DEVICE_DT_GET(DT_ALIAS(watchdog0));

K_TIMER_DEFINE(tick_timer, NULL, NULL);

static void log_reset_cause(void)
{
	uint32_t cause = 0;

	if (hwinfo_get_reset_cause(&cause) == 0) {
		hwinfo_clear_reset_cause();
		LOG_INF("reset cause 0x%x%s", cause,
			(cause & RESET_WATCHDOG) ? " (WATCHDOG: the firmware hung)" : "");
	}
}

/* returns the watchdog channel to feed, or a negative error */
static int watchdog_start(void)
{
	const struct wdt_timeout_cfg timeout = {
		.window.max = WATCHDOG_TIMEOUT_MS,
		.flags = WDT_FLAG_RESET_SOC,
	};

	if (!device_is_ready(watchdog)) {
		return -ENODEV;
	}

	int channel = wdt_install_timeout(watchdog, &timeout);

	if (channel < 0) {
		return channel;
	}

	/* pause while the debugger has the CPU halted, or every breakpoint resets the board */
	int err = wdt_setup(watchdog, WDT_OPT_PAUSE_HALTED_BY_DBG);

	return err < 0 ? err : channel;
}

static int gpio_init(void)
{
	if (!gpio_is_ready_dt(&heartbeat) || !gpio_is_ready_dt(&res_in) ||
	    !gpio_is_ready_dt(&bots_in)) {
		return -ENODEV;
	}

	int err = gpio_pin_configure_dt(&heartbeat, GPIO_OUTPUT_INACTIVE);

	if (err == 0) {
		err = gpio_pin_configure_dt(&res_in, GPIO_INPUT);
	}
	if (err == 0) {
		err = gpio_pin_configure_dt(&bots_in, GPIO_INPUT);
	}

	return err;
}

static void task_10ms(void)
{
	/* a read error returns -errno: only a clean 1 counts as "high" */
	acq1.res = gpio_pin_get_dt(&res_in) == 1;
	acq1.bots = gpio_pin_get_dt(&bots_in) == 1;

	int err = analog_read(&acq1.analog);

	if (err < 0) {
		/* send nothing: a missing frame is detected by the receiver, a wrong one is not */
		LOG_ERR_RATELIMIT("ADC read failed: %d", err);
		return;
	}

	acq1.brake_bar = brake_bar_from_counts(acq1.analog.brake_counts, acq1.analog.vdda_v);

	can_msgs_send_apps(acq1.analog.apps1_counts, acq1.analog.apps2_counts);
	can_msgs_send_aqt1(acq1.brake_bar, acq1.res, acq1.bots);
}

static void task_500ms(void)
{
	LOG_INF("APPS1 %.1f APPS2 %.1f | brake %.2f bar (adc %.1f) | RES %d BOTS %d",
		(double)acq1.analog.apps1_counts, (double)acq1.analog.apps2_counts,
		(double)acq1.brake_bar, (double)acq1.analog.brake_counts, acq1.res, acq1.bots);
	LOG_INF("VDDA %.3f V | MCU %.0f C", (double)acq1.analog.vdda_v,
		(double)analog_mcu_temp_c());
}

int main(void)
{
	log_reset_cause();

	/* started first: if any init below fails we return, nobody feeds it, and the board
	 * resets and tries again
	 */
	int channel = watchdog_start();

	if (channel < 0) {
		LOG_ERR("watchdog init failed: %d", channel);
		return 0;
	}

	int err = gpio_init();

	if (err == 0) {
		err = analog_init();
	}
	if (err == 0) {
		err = can_bus_init();
	}
	if (err < 0) {
		LOG_ERR("init failed: %d", err);
		return 0;
	}
	LOG_INF("T28 Acquisition 1 running");

	/* a periodic timer keeps the 10 ms period however long the tasks take */
	k_timer_start(&tick_timer, K_MSEC(TICK_MS), K_MSEC(TICK_MS));

	for (uint32_t tick = 1;; tick++) {
		k_timer_status_sync(&tick_timer);
		wdt_feed(watchdog, channel);

		task_10ms();

		if (tick % 10 == 0) {
			gpio_pin_toggle_dt(&heartbeat);
			can_bus_check();
		}
		if (tick % 50 == 0) {
			task_500ms();
		}
	}

	return 0;
}
