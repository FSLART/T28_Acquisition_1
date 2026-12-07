/* Analog inputs: APPS1, APPS2, front brake pressure, VDDA and chip temperature. */
#ifndef ANALOG_H_
#define ANALOG_H_

struct analog_reading {
	float apps1_counts; /* averaged ADC counts, 0..4095 */
	float apps2_counts;
	float brake_counts;
	float vdda_v;       /* measured analog supply, 0 if the measurement failed */
};

int analog_init(void);
int analog_read(struct analog_reading *out); /* 0 on success; out is untouched on error */
float analog_mcu_temp_c(void);

#endif /* ANALOG_H_ */
