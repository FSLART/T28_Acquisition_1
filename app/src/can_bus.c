#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "can_bus.h"

LOG_MODULE_REGISTER(can_bus, LOG_LEVEL_INF);

#define RESTART_INTERVAL_MS 1000

struct bus {
	const struct device *dev;
	const char *name;
	bool started;
	int64_t last_start_ms;
	enum can_state last_state;
	uint32_t tx_ok;      /* acknowledged by another node */
	uint32_t tx_dropped; /* never made it to the bus */
};

/* not static const: watch tx_ok / tx_dropped in the debugger */
static struct bus buses[CAN_BUS_COUNT] = {
	[CAN_AUTONOMOUS] = {.dev = DEVICE_DT_GET(DT_ALIAS(can_autonomous)), .name = "autonomous"},
	[CAN_POWERTRAIN] = {.dev = DEVICE_DT_GET(DT_ALIAS(can_powertrain)), .name = "powertrain"},
};

static void start(struct bus *bus)
{
	int err = can_start(bus->dev);

	bus->started = (err == 0 || err == -EALREADY);
	bus->last_start_ms = k_uptime_get();
	if (!bus->started) {
		LOG_WRN("%s: start failed (%d), will retry", bus->name, err);
	}
}

int can_bus_init(void)
{
	for (int i = 0; i < CAN_BUS_COUNT; i++) {
		if (!device_is_ready(buses[i].dev)) {
			return -ENODEV;
		}
		/* a failed start (e.g. bus stuck) is not fatal: can_bus_check() retries */
		start(&buses[i]);
	}

	return 0;
}

/* runs in interrupt context */
static void tx_done(const struct device *dev, int error, void *user_data)
{
	struct bus *bus = user_data;

	ARG_UNUSED(dev);
	if (error == 0) {
		bus->tx_ok++;
	} else {
		bus->tx_dropped++;
	}
}

void can_bus_send(enum can_bus_id id, uint32_t std_id, const uint8_t *data, uint8_t len)
{
	struct bus *bus = &buses[id];
	struct can_frame frame = {.id = std_id, .dlc = len};

	__ASSERT_NO_MSG(len <= CAN_MAX_DLEN);
	memcpy(frame.data, data, len);

	/* K_NO_WAIT: never block the 10 ms loop */
	int err = can_send(bus->dev, &frame, K_NO_WAIT, tx_done, bus);

	if (err == -EAGAIN) {
		/* all 3 mailboxes still hold old values: throw them away and queue this one,
		 * so a reconnected bus does not get stale pedal positions
		 */
		(void)can_stop(bus->dev);
		start(bus);
		err = can_send(bus->dev, &frame, K_NO_WAIT, tx_done, bus);
	}

	if (err != 0) {
		bus->tx_dropped++;
	}
}

void can_bus_check(void)
{
	for (int i = 0; i < CAN_BUS_COUNT; i++) {
		struct bus *bus = &buses[i];
		struct can_bus_err_cnt count;
		enum can_state state;

		if (!bus->started && k_uptime_get() - bus->last_start_ms >= RESTART_INTERVAL_MS) {
			start(bus);
		}

		if (can_get_state(bus->dev, &state, &count) == 0 && state != bus->last_state) {
			static const char *const names[] = {
				[CAN_STATE_ERROR_ACTIVE] = "error-active (OK)",
				[CAN_STATE_ERROR_WARNING] = "error-warning",
				[CAN_STATE_ERROR_PASSIVE] = "error-passive",
				[CAN_STATE_BUS_OFF] = "bus-off",
				[CAN_STATE_STOPPED] = "stopped",
			};

			LOG_INF("%s: %s, TEC %u REC %u", bus->name, names[state],
				count.tx_err_cnt, count.rx_err_cnt);
			bus->last_state = state;
		}
	}
}
