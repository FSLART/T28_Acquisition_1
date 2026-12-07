# LART T28 - Acquisition Board 1 firmware (Zephyr)

# Objective

This worksheet takes you from an empty project to the complete firmware of Acquisition
Board 1, written on [Zephyr RTOS](https://zephyrproject.org/). The reference is the T26
firmware ([FSLART/T26_Acquisition_1](https://github.com/FSLART/T26_Acquisition_1), STM32
HAL). At each step you see what the HAL code did, how Zephyr does it, and why.

The finished code is already in this repository. To learn it, type it yourself in a fresh
copy of the [template](https://github.com/FSLART/T28_Firmware_Template) and compare.

## Prerequisite

Set up your PC with [Linux](docs/linux.md) or [Windows (WSL2)](docs/windows.md): you need
the `~/lart-zephyr` workspace and the Zephyr SDK. Install `just` (`sudo apt install just`).

Quick start for the finished code:

```bash
just build
```

```bash
just flash
```

```bash
just test
```

> The board has **not been tested on hardware yet**. Read
> [Before it goes on the car](#before-it-goes-on-the-car).

# 1. Understand the board

![System overview](docs/diagrams/01-system-overview.png)

Every flowchart is a PNG with an editable draw.io file next to it in
[docs/diagrams](docs/diagrams).

| Signal | Connector pin | MCU pin | Type |
|---|---|---|---|
| 24 V from PDM / GND | J1-1 / J1-2 | - | supply |
| CAN autonomous H / L | J1-3 / J1-5 (also J1-7 / J1-9) | PA11, PA12 (CAN1) | CAN 2.0, 1 Mbit/s |
| CAN powertrain H / L | J1-4 / J1-6 (also J1-8 / J1-10) | PB12, PB13 (CAN2) | CAN 2.0, 1 Mbit/s |
| APPS 1 (5 V J3-1, GND J3-6) | J2-1 | PA7 (ADC1_IN7) | analog |
| APPS 2 (5 V J3-2, GND J3-8) | J2-3 | PB0 (ADC1_IN8) | analog |
| Front brake pressure (5 V J3-3, GND J3-10) | J2-5 | PB1 (ADC1_IN9) | analog |
| RES | J2-6 | PC8 | digital |
| BOTS | J2-8 | PC7 | digital |
| Heartbeat LED | - | PC11 | digital output |
| Console | - | PA9 TX, PA10 RX | UART 115200 |

Connector pins come from the T28 wiring diagram. MCU pins come from the T26 CubeMX
project (`T26_Acquisition_1.ioc`).

What the board does, every 10 ms:

| Message | Bus | Content |
|---|---|---|
| `APPS_ADC_Raw`, ID `0x50`, 4 bytes | powertrain | APPS1 and APPS2 ADC counts x10, little-endian |
| `AQT1`, ID `0x710`, 3 bytes | autonomous | brake pressure x10 (bytes 0-1), RES (byte 2 bit 0), BOTS (byte 2 bit 1) |

## From HAL to Zephyr

| T26 (CubeMX + HAL) | T28 (Zephyr) |
|---|---|
| `.ioc` clicks, generated `MX_..._Init()` | devicetree (`.dts`, `.overlay`) |
| `HAL_..._MODULE_ENABLED` | Kconfig (`prj.conf`) |
| `hcan1`, `hadc1` handles | `const struct device *`, `*_dt_spec` |
| `HAL_GPIO_ReadPin` | `gpio_pin_get_dt` |
| `HAL_ADC_Start_DMA` | `adc_read_dt` |
| `HAL_CAN_AddTxMessage` | `can_send` |
| TIM7 interrupt + `if (now - last >= 10)` | `k_timer` + `k_timer_status_sync` |
| `HAL_IWDG_Refresh` | `wdt_feed` |
| `printf` retargeted to a blocking UART | `LOG_INF` (printed by a background thread) |
| `HAL_OK` / `HAL_ERROR` | `0` / negative `errno` (`-EAGAIN`, `-ENODEV`, ...) |

# 2. How a Zephyr project is built

![Build flow](docs/diagrams/09-build.png)

Three questions, three places:

1. **What hardware exists?** The *devicetree*. A tree of nodes (`&can1`, `&adc1`) with
   properties. Nodes are `disabled` until you set `status = "okay"`.
2. **Which software is compiled in?** *Kconfig*: `CONFIG_CAN=y` in `prj.conf`.
3. **What does the board do?** Your C code.

Words you will meet:

- **node label** (`can1:`): a name to reference a node, `DT_NODELABEL(can1)`.
- **alias** (`can-powertrain = &can2`): a name for the *role*, so the code does not care
  which controller plays it, `DT_ALIAS(can_powertrain)`.
- **`zephyr,user`**: a free node for your application's own pins and channels.
- **pinctrl**: which alternate function each pin gets (`&can1_rx_pa11`).
- **`*_dt_spec`**: a C struct filled **at build time** from the devicetree (port, pin,
  flags). If the node does not exist, the build fails, not the car.

```
justfile                  command shortcuts
west.yml, zephyr/         Zephyr version; makes boards/ and lib/ visible
boards/lart/t28_acq1/     the board: chip, clocks, pins
app/                      the firmware
  prj.conf                features on/off
  boards/t28_acq1.overlay which ADC channels the app reads
  src/                    main.c, analog.c, can_bus.c, can_msgs.c
lib/brake/                pure math, tested on the PC
lib/dbc/                  CAN pack code generated from T26_DBC (do not edit)
tests/lib/brake/          unit tests
```

# 3. Create the project

1. On GitHub, **Use this template** on `FSLART/T28_Firmware_Template` and clone the result.
2. Rename the example board:

    ```bash
    mv boards/lart/example_board boards/lart/t28_acq1
    ```

    ```bash
    for f in boards/lart/t28_acq1/*example_board*; do mv "$f" "${f/example_board/t28_acq1}"; done
    ```

    ```bash
    grep -rliE example_board boards app docs justfile | xargs sed -i 's/example_board/t28_acq1/g; s/EXAMPLE_BOARD/T28_ACQ1/g'
    ```

    (`grep -i` matters: `Kconfig.t28_acq1` only has the upper-case name.)

3. Delete what this board does not use:

    ```bash
    rm -r app/Kconfig lib/sensor lib/include/lart/sensor.h tests/lib/sensor
    ```

4. In `lib/CMakeLists.txt` and `lib/Kconfig`, replace the `sensor` entries with the
   `brake` ones (step 7).
5. Copy the `justfile` of this repository. It builds from any folder, using the Zephyr in
   `~/lart-zephyr` (set `LART_WORKSPACE` if yours is elsewhere).

# 4. Describe the hardware

Replace `boards/lart/t28_acq1/t28_acq1.dts`:

```dts
/*
 * LART T28 Acquisition 1: STM32F412RE, front of the car.
 *
 * Connector pins come from the T28 wiring diagram. MCU pins are the ones of the
 * T26_Acquisition_1 CubeMX project: check them against the T28 schematic.
 */
/dts-v1/;
#include <st/f4/stm32f412Xe.dtsi>
#include <st/f4/stm32f412r(e-g)tx-pinctrl.dtsi>
#include <zephyr/dt-bindings/gpio/gpio.h>

/ {
	model = "LART T28 Acquisition 1";
	compatible = "lart,t28-acq1";

	chosen {
		zephyr,console = &usart1;
		zephyr,shell-uart = &usart1;
		zephyr,sram = &sram0;
		zephyr,flash = &flash0;
		zephyr,canbus = &can1;
	};

	leds {
		compatible = "gpio-leds";

		heartbeat_led: led_0 {
			gpios = <&gpioc 11 GPIO_ACTIVE_HIGH>;
			label = "Heartbeat LED";
		};
	};

	/* digital inputs, no internal pull: the board has an external circuit */
	zephyr,user {
		res-gpios = <&gpioc 8 GPIO_ACTIVE_HIGH>;  /* J2-6 */
		bots-gpios = <&gpioc 7 GPIO_ACTIVE_HIGH>; /* J2-8 */
	};

	aliases {
		led0 = &heartbeat_led;
		watchdog0 = &iwdg;
		can-autonomous = &can1; /* J1-3 (H) / J1-5 (L) */
		can-powertrain = &can2; /* J1-4 (H) / J1-6 (L) */
	};
};

/* 8 MHz crystal */
&clk_hse {
	clock-frequency = <DT_FREQ_M(8)>;
	status = "okay";
};

/* SYSCLK = 8 MHz / 4 * 96 / 2 = 96 MHz */
&pll {
	div-m = <4>;
	mul-n = <96>;
	div-p = <2>;
	div-q = <4>;
	clocks = <&clk_hse>;
	status = "okay";
};

/* APB1 = 48 MHz (CAN), APB2 = 96 MHz (ADC, UART) */
&rcc {
	clocks = <&pll>;
	clock-frequency = <DT_FREQ_M(96)>;
	ahb-prescaler = <1>;
	apb1-prescaler = <2>;
	apb2-prescaler = <1>;
};

&usart1 {
	pinctrl-0 = <&usart1_tx_pa9 &usart1_rx_pa10>;
	pinctrl-names = "default";
	current-speed = <115200>;
	status = "okay";
};

/* both buses CAN 2.0 at 1 Mbit/s (the T26 board ran the powertrain bus at 500k) */
&can1 {
	pinctrl-0 = <&can1_rx_pa11 &can1_tx_pa12>;
	pinctrl-names = "default";
	bitrate = <1000000>;
	status = "okay";
};

&can2 {
	pinctrl-0 = <&can2_rx_pb12 &can2_tx_pb13>;
	pinctrl-names = "default";
	bitrate = <1000000>;
	status = "okay";
};

/* ADC clock = 96 MHz / 4 = 24 MHz (max 36 MHz) */
&adc123_common {
	st,adc-prescaler = <4>;
	status = "okay";
};

&dma2 {
	status = "okay";
};

/* APPS1 PA7 (J2-1), APPS2 PB0 (J2-3), front brake pressure PB1 (J2-5) */
&adc1 {
	pinctrl-0 = <&adc1_in7_pa7 &adc1_in8_pb0 &adc1_in9_pb1>;
	pinctrl-names = "default";
	/* DMA2 stream 0, channel 0: peripheral to memory, 16-bit */
	dmas = <&dma2 0 0 (STM32_DMA_PERIPH_RX | STM32_DMA_MEM_16BITS |
			   STM32_DMA_PERIPH_16BITS) STM32_DMA_FIFO_FULL>;
	dma-names = "adc";
	status = "okay";
};

/* internal channels: measure VDDA and the chip temperature */
&vref {
	status = "okay";
};

&die_temp {
	status = "okay";
};

/* independent watchdog, runs from its own 32 kHz oscillator */
&iwdg {
	status = "okay";
};
```

Read it with the `.ioc` next to you:

- **Clocks.** `8 MHz / div-m 4 x mul-n 96 / div-p 2 = 96 MHz`. APB1 is half (48 MHz) and
  feeds both CAN controllers.
- **CAN bit timing.** You only write `bitrate`. Zephyr computes what CubeMX made you set
  by hand (prescaler 3, 11 + 4 time quanta).
- **CAN2.** On this chip CAN2 shares hardware with CAN1, so CAN1 must stay enabled.
- **ADC DMA.** `dmas = <&dma2 0 0 ...>` is DMA2, stream 0, channel 0: the same as
  `hdma_adc1` in `HAL_ADC_MspInit`.
- **`vref`, `die_temp`.** Internal channels, already described by Zephyr; you only enable
  them.

# 5. First program: heartbeat

**HAL:** `MX_GPIO_Init` plus `HAL_GPIO_TogglePin` every 100 ms.

1. `app/prj.conf`:

    ```
    CONFIG_GPIO=y
    CONFIG_LOG=y
    ```

2. Delete the template's `app/boards/t28_acq1.overlay` for now.
3. `app/CMakeLists.txt`, with only `src/main.c` in `target_sources`.
4. `app/src/main.c`:

    ```c
    #include <zephyr/drivers/gpio.h>
    #include <zephyr/kernel.h>
    #include <zephyr/logging/log.h>

    LOG_MODULE_REGISTER(acq1, LOG_LEVEL_INF);

    static const struct gpio_dt_spec heartbeat = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

    int main(void)
    {
    	if (!gpio_is_ready_dt(&heartbeat) ||
    	    gpio_pin_configure_dt(&heartbeat, GPIO_OUTPUT_INACTIVE) < 0) {
    		return 0;
    	}
    	LOG_INF("hello from T28 Acquisition 1");

    	while (true) {
    		gpio_pin_toggle_dt(&heartbeat);
    		k_msleep(100);
    	}

    	return 0;
    }
    ```

5. Build, flash and open the console:

    ```bash
    just build -p always
    ```

    ```bash
    just flash
    ```

    ```bash
    just monitor
    ```

The LED blinks and the console says `hello from T28 Acquisition 1`. This proves clocks,
LED pin, UART and flashing all work before you add anything else.

**Questions**

1. Where does the code say that the LED is on PC11?
2. What happens at build time if you delete the `led0` alias?

<details><summary>Answers</summary>

1. Nowhere. The code asks for the alias `led0`; the `.dts` says that is `gpioc 11`.
2. The build fails inside `GPIO_DT_SPEC_GET`. Wrong hardware descriptions are caught
   before flashing.

</details>

# 6. Read the analog inputs

![Analog read](docs/diagrams/04-analog-read.png)

**HAL:** ADC1 scanned continuously into a circular DMA buffer; every 10 ms the code
averaged the last 16 samples of each channel.

**Zephyr:** every 10 ms we ask for 16 sweeps. `adc_read_dt` puts the thread to sleep, DMA
fills the buffer (about 1 ms), the thread wakes up and averages. Same filtering, and the
data is never older than the request.

1. `app/boards/t28_acq1.overlay`: which channels, and how long each is sampled.

    ```dts
    /*
     * Which ADC channels the app reads, and how. Keep them in ascending channel order:
     * that is the order the ADC converts and stores them (see src/analog.c).
     */
    / {
    	zephyr,user {
    		io-channels = <&adc1 7>, <&adc1 8>, <&adc1 9>; /* APPS1, APPS2, brake */
    	};
    };

    &adc1 {
    	#address-cells = <1>;
    	#size-cells = <0>;

    	channel@7 {
    		reg = <7>;
    		zephyr,gain = "ADC_GAIN_1";
    		zephyr,reference = "ADC_REF_INTERNAL";
    		zephyr,acquisition-time = <ADC_ACQ_TIME(ADC_ACQ_TIME_TICKS, 480)>;
    		zephyr,resolution = <12>;
    	};

    	channel@8 {
    		reg = <8>;
    		zephyr,gain = "ADC_GAIN_1";
    		zephyr,reference = "ADC_REF_INTERNAL";
    		zephyr,acquisition-time = <ADC_ACQ_TIME(ADC_ACQ_TIME_TICKS, 480)>;
    		zephyr,resolution = <12>;
    	};

    	channel@9 {
    		reg = <9>;
    		zephyr,gain = "ADC_GAIN_1";
    		zephyr,reference = "ADC_REF_INTERNAL";
    		zephyr,acquisition-time = <ADC_ACQ_TIME(ADC_ACQ_TIME_TICKS, 480)>;
    		zephyr,resolution = <12>;
    	};
    };
    ```

2. Add to `app/prj.conf`:

    ```
    CONFIG_ADC=y
    CONFIG_ADC_STM32_DMA=y
    CONFIG_SENSOR=y
    CONFIG_FPU=y
    CONFIG_CBPRINTF_FP_SUPPORT=y
    ```

3. `app/src/analog.h`:

    ```c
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
    ```

4. `app/src/analog.c`:

    ```c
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
    ```

5. Add `src/analog.c` to `app/CMakeLists.txt` and test with this temporary `main.c`:

    ```c
    #include <zephyr/kernel.h>
    #include <zephyr/logging/log.h>

    #include "analog.h"

    LOG_MODULE_REGISTER(acq1, LOG_LEVEL_INF);

    int main(void)
    {
    	struct analog_reading r;
    	int err = analog_init();

    	if (err < 0) {
    		LOG_ERR("analog init failed: %d", err);
    		return 0;
    	}

    	while (true) {
    		err = analog_read(&r);
    		if (err < 0) {
    			LOG_ERR("ADC read failed: %d", err);
    		} else {
    			LOG_INF("APPS1 %.1f APPS2 %.1f brake %.1f VDDA %.3f V",
    				(double)r.apps1_counts, (double)r.apps2_counts,
    				(double)r.brake_counts, (double)r.vdda_v);
    		}
    		k_msleep(500);
    	}

    	return 0;
    }
    ```

6. Build and flash. Move the pedal: APPS1 and APPS2 must both change.

Things to understand:

- **Sampling time (480 cycles).** The ADC charges a tiny capacitor from your signal. A
  longer time tolerates weaker signal sources.
- **Channel order.** The ADC converts in ascending channel number, so `samples[i][0]` is
  channel 7. The enum in `analog.c` and the overlay must follow that order.
- **VDDA.** An ADC count is a fraction of the supply voltage, not a voltage. `VREFINT` is
  a fixed internal voltage measured at the factory; reading it tells us the real supply.
- **Why APPS are sent as counts:** pedal calibration and the plausibility check live in
  the VCU.

**Questions**

1. Why average 16 samples instead of taking one?
2. The pin is at half of VDDA. How many counts do you read?

<details><summary>Answers</summary>

1. Random noise shrinks by about the square root of the number of samples (4x here).
2. About 2048 of 4095.

</details>

# 7. Convert brake pressure, and test it on the PC

![Brake pressure](docs/diagrams/05-brake-pressure.png)

The sensor (Bosch 0 261 545 053) gives 0.5 V at 0 bar and 4.5 V at 140 bar, reduced by a
divider (x0.667) to fit the ADC. This is pure math, so it goes in `lib/` where a test can
check it without a board.

1. `lib/include/lart/brake.h`:

    ```c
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
    ```

2. `lib/brake/brake.c`:

    ```c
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
    ```

3. `lib/brake/CMakeLists.txt`:

    ```cmake
    zephyr_library()
    zephyr_library_sources(brake.c)
    ```

4. `lib/CMakeLists.txt`:

    ```cmake
    # One subfolder per module, built only when the app enables its CONFIG_LART_* option.
    zephyr_include_directories(include)

    add_subdirectory_ifdef(CONFIG_LART_BRAKE brake)
    add_subdirectory_ifdef(CONFIG_LART_DBC dbc)
    ```

5. In `lib/Kconfig`, replace `config LART_SENSOR` with:

    ```kconfig
    config LART_BRAKE
    	bool "Front brake pressure conversion"
    ```

    and add `CONFIG_LART_BRAKE=y` to `app/prj.conf`.

6. `tests/lib/brake/src/main.c`:

    ```c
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
    ```

    Copy `CMakeLists.txt`, `prj.conf` and `testcase.yaml` from `tests/lib/brake/` here.

7. Run the tests:

    ```bash
    just test
    ```

    Expect `3 of 3 executed test cases passed`.

**Question:** change `BRAKE_DIVIDER_RATIO` to `0.5` and run the tests. Which fail, and why
do the others still pass?

<details><summary>Answer</summary>

Only `test_zero_and_midrange` fails, on its fixed value (2144.3 counts is no longer
70 bar). The other checks build their inputs from the same constants, so they test the
logic (zero, clamping, VDDA fallback), not the calibration.

</details>

# 8. Send on CAN

![Frames](docs/diagrams/08-can-frames.png)

A CAN frame is an ID plus up to 8 bytes. Which signal sits in which bits is defined by the
DBC; `lib/dbc/` has the functions generated from it, so you never shift bytes by hand.

1. Add `CONFIG_CAN=y` and `CONFIG_LART_DBC=y` to `app/prj.conf`.
2. `app/src/can_msgs.h`:

    ```c
    /* The two frames this board sends, packed with the code generated from the DBC. */
    #ifndef CAN_MSGS_H_
    #define CAN_MSGS_H_

    #include <stdbool.h>

    /* APPS_ADC_Raw (0x50) on the powertrain bus */
    void can_msgs_send_apps(float apps1_counts, float apps2_counts);

    /* AQT1 (0x710) on the autonomous bus */
    void can_msgs_send_aqt1(float brake_bar, bool res, bool bots);

    #endif /* CAN_MSGS_H_ */
    ```

3. `app/src/can_msgs.c`:

    ```c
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
    ```

## Sending the latest value

![CAN send](docs/diagrams/06-can-send.png)

The controller has 3 **TX mailboxes**. A frame stays there until another node
**acknowledges** it. If nobody does (cable off, other nodes unpowered), the mailboxes fill
with old pedal positions. The T26 code aborted the older copy through registers; Zephyr
has no per-frame abort, so when all three are full we stop and start the controller, which
discards them.

## Watching the bus

![CAN check](docs/diagrams/07-can-check.png)

Each controller counts errors (**TEC** transmit, **REC** receive). The state goes from
`error-active` (normal) to `error-warning` (96), `error-passive` (128) and `bus-off`
(256). Zephyr recovers from bus-off by itself.

4. `app/src/can_bus.h`:

    ```c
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
    ```

5. `app/src/can_bus.c`:

    ```c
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
    ```

**Questions**

1. Why `K_NO_WAIT` and not `K_FOREVER`?
2. Your board is alone on the bench. Which state do you expect, and why not `bus-off`?

<details><summary>Answers</summary>

1. With `K_FOREVER` a dead bus would block the loop, the watchdog would not be fed and the
   board would reset forever. One bus would also stop the other.
2. `error-passive`. A missing acknowledge stops raising TEC once the controller is
   passive, so it never reaches bus-off.

</details>

# 9. Put it together

![Boot](docs/diagrams/02-boot.png)

![Main loop](docs/diagrams/03-main-loop.png)

1. `app/prj.conf`, final:

    ```
    # Drivers
    CONFIG_GPIO=y
    CONFIG_ADC=y
    CONFIG_ADC_STM32_DMA=y
    CONFIG_CAN=y
    CONFIG_SENSOR=y
    CONFIG_WATCHDOG=y
    CONFIG_HWINFO=y

    # Console messages (printed by a background thread, they do not delay the loop)
    CONFIG_LOG=y
    CONFIG_FPU=y
    CONFIG_CBPRINTF_FP_SUPPORT=y

    # Our libraries
    CONFIG_LART_BRAKE=y
    CONFIG_LART_DBC=y
    ```

2. `app/CMakeLists.txt`, final:

    ```cmake
    cmake_minimum_required(VERSION 3.20.0)

    find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
    project(app LANGUAGES C)

    target_sources(app PRIVATE
    	src/main.c
    	src/analog.c
    	src/can_bus.c
    	src/can_msgs.c
    )
    ```

3. `app/src/main.c`, final:

    ```c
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
    ```

Things to understand:

- **No `while(1)` polling a millisecond counter.** `k_timer_status_sync` puts the thread to
  sleep until the next tick. The CPU is free for the log thread and interrupts meanwhile.
- **The watchdog** is a separate hardware counter. If the loop stops feeding it for 2 s,
  it resets the chip. The boot log tells you that this was the reason.
- **RES and BOTS** are read as they are, no debounce, as in T26.
- **If the ADC fails, nothing is sent.** The receiver can detect a missing message; it
  cannot detect a believable wrong one.

**Questions**

1. Why is the watchdog started before the other initialisations?
2. What would change if `task_500ms` printed with a blocking UART, as in T26?
3. Why does the watchdog need `WDT_OPT_PAUSE_HALTED_BY_DBG`?

<details><summary>Answers</summary>

1. So that a failed initialisation ends in a reset and a new attempt, not a dead board.
2. About 150 characters at 115200 baud take about 13 ms: one 10 ms period would be late.
3. It keeps counting while you sit at a breakpoint and would reset the board under the
   debugger.

</details>

# 10. Test on the bench

1. Flash and open the console (`just flash`, `just monitor`). Expect:

    ```
    <inf> acq1: reset cause 0x...
    <inf> acq1: T28 Acquisition 1 running
    <inf> acq1: APPS1 ... APPS2 ... | brake ... bar (adc ...) | RES 0 BOTS 0
    <inf> acq1: VDDA 3.3.. V | MCU .. C
    ```

2. Heartbeat LED toggles every 100 ms.
3. Connect a USB-CAN adapter (with 120 Ω termination) to one bus:

    ```bash
    sudo ip link set can0 up type can bitrate 1000000
    ```

    ```bash
    candump -t d can0
    ```

    Powertrain: `050 [4]` every 10 ms. Autonomous: `710 [3]` every 10 ms.
4. Unplug and replug the CAN adapter: the console reports the state change and the frames
   come back with current values.
5. Ground / drive the RES and BOTS inputs and check byte 2 of `0x710`.
6. **Calibrate the brake.** With 0 bar in the line, read `adc ...` from the console and put
   that number in `BRAKE_ZERO_COUNTS`. Rebuild and flash.

# Before it goes on the car

- [ ] **MCU pins** checked against the T28 schematic (they were copied from T26).
- [ ] **Powertrain bus at 1 Mbit/s**: the wiring diagram says 1M, the T26 firmware used
      500 kbit/s. Every node on that bus (VCU, ...) must use the same rate.
- [ ] **CAN IDs and DBC**: this uses the T26 DBC. Check that T28 keeps `0x50` and `0x710`.
- [ ] **Brake calibration** (step 10.6) and divider ratio measured with a multimeter.
- [ ] Bench tests of step 10 passed, including APPS values against the T26 board.
- [ ] Add `T28_Acquisition_1` (with `dbc_dir: lib/dbc`) to the sync matrix of
      [FSLART/T26_DBC](https://github.com/FSLART/T26_DBC), so DBC changes reach this repo.

Differences from the T26 firmware:

| T26 | T28 |
|---|---|
| ADC runs continuously | 16 sweeps on request every 10 ms |
| Aborts the older copy of a frame | Restarts the controller when all mailboxes are full |
| Accepts all standard frames (and ignores them) | No RX filter: the board only transmits (it still acknowledges) |
| `acq1` struct with everything for Live Expressions | smaller `acq1` struct; CAN counters in `buses` (`can_bus.c`) |
| Powertrain at 500 kbit/s | 1 Mbit/s |

# Optional exercises

1. Add a `lib/sensor`-style check (see the template) that flags an APPS shorted to ground
   or to 5 V, and test it on the PC.
2. Move `task_500ms` to its own thread with `K_THREAD_DEFINE` and a lower priority. What
   must you think about now that two threads read `acq1`?
3. Enable `CONFIG_SHELL=y` and `CONFIG_CAN_SHELL=y` and inspect the buses from the console
   with the `can` command.
4. Read the final devicetree in `build/zephyr/zephyr.dts` and find where each property of
   `&can1` came from.

# Links

- [Zephyr docs](https://docs.zephyrproject.org/latest/)
- [Devicetree](https://docs.zephyrproject.org/latest/build/dts/index.html)
- [ADC](https://docs.zephyrproject.org/latest/hardware/peripherals/adc.html),
  [CAN](https://docs.zephyrproject.org/latest/hardware/peripherals/can/index.html),
  [GPIO](https://docs.zephyrproject.org/latest/hardware/peripherals/gpio.html),
  [Watchdog](https://docs.zephyrproject.org/latest/hardware/peripherals/watchdog.html)
