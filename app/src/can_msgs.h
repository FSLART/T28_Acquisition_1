/* The two frames this board sends, packed with the code generated from the DBC. */
#ifndef CAN_MSGS_H_
#define CAN_MSGS_H_

#include <stdbool.h>

/* APPS_ADC_Raw (0x50) on the powertrain bus */
void can_msgs_send_apps(float apps1_counts, float apps2_counts);

/* AQT1 (0x710) on the autonomous bus */
void can_msgs_send_aqt1(float brake_bar, bool res, bool bots);

#endif /* CAN_MSGS_H_ */
