/*
 * Front brake pressure, Bosch 0 261 545 053: 5 V supply, 0.5 V = 0 bar, 4.5 V = 140 bar,
 * through a divider to the ADC pin. Pure math, unit-tested on the PC (tests/lib/brake).
 */
#ifndef LART_BRAKE_H_
#define LART_BRAKE_H_

/* ADC counts with the brake line at 0 bar. CALIBRATE on the real board.
 * 489 was measured on the T26 board (nominal would be 414).
 */
#define BRAKE_ZERO_COUNTS     489.0f
#define BRAKE_DIVIDER_RATIO   0.667f   /* V_pin / V_sensor */
#define BRAKE_VOLTS_PER_BAR   0.02857f /* 4.0 V / 140 bar */
#define BRAKE_MAX_BAR         140.0f

/* VDDA outside this band is not trusted and the nominal value is used */
#define BRAKE_VDDA_NOMINAL_V  3.3f
#define BRAKE_VDDA_MIN_V      2.9f
#define BRAKE_VDDA_MAX_V      3.6f

/* Averaged 12-bit ADC counts and the measured VDDA to bar, clamped to 0..BRAKE_MAX_BAR. */
float brake_bar_from_counts(float counts, float vdda_v);

#endif /* LART_BRAKE_H_ */
