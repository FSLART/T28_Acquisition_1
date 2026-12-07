/* The two CAN buses: start, send the latest value, report errors. */
#ifndef CAN_BUS_H_
#define CAN_BUS_H_

#include <stdint.h>

enum can_bus_id {
	CAN_AUTONOMOUS, /* CAN1 */
	CAN_POWERTRAIN, /* CAN2 */
	CAN_BUS_COUNT,
};

int can_bus_init(void);
void can_bus_send(enum can_bus_id id, uint32_t std_id, const uint8_t *data, uint8_t len);
void can_bus_check(void); /* call every 100 ms */

#endif /* CAN_BUS_H_ */
