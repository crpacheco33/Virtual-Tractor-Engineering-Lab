# M02 — Virtual Hardware and HAL

## Responsibility

Expose firmware-facing peripherals without physical hardware. Connect those peripherals to the plant model.

## Boundary

The HAL translates between plant quantities and firmware-facing reads and writes. It does not run ECU state machines and it does not decode telemetry for the UI.

## Context model

```c
typedef struct VtelHalContext VtelHalContext;

typedef enum VtelHalStatus {
    VTEL_HAL_OK = 0,
    VTEL_HAL_INVALID_ARGUMENT = 1,
    VTEL_HAL_UNSUPPORTED_CHANNEL = 2,
    VTEL_HAL_QUEUE_FULL = 3,
    VTEL_HAL_EMPTY = 4
} VtelHalStatus;
```

Each ECU receives its own context. Contexts are independent. There is no process-global HAL state.

## P1 API

- `vtel_hal_adc_read(ctx, channel, out_raw)`
- `vtel_hal_gpio_read(ctx, pin, out_level)`
- `vtel_hal_gpio_write(ctx, pin, level)`
- `vtel_hal_pwm_set(ctx, channel, duty_permille)`
- `vtel_hal_can_send(ctx, frame)`
- `vtel_hal_can_receive(ctx, out_frame)`

## Channel map for the Engine ECU context

| Resource | Identifier | Meaning |
| --- | --- | --- |
| ADC | 0 | Coolant temperature |
| ADC | 1 | Engine rpm |
| PWM | 0 | Cooling actuator command, 0 to 1000 permille |
| PWM | 1 | Throttle actuator command, 0 to 1000 permille |
| GPIO | any | Unsupported on the Engine context; returns `VTEL_HAL_UNSUPPORTED_CHANNEL` |

## Additional P4 contexts

| Context | ADC | PWM / GPIO |
| --- | --- | --- |
| Transmission | 0 RPM, 1 speed 0..80 km/h | GPIO 0..2 gear bits |
| Hydraulic | 0 pressure 0..250 bar | PWM 0 valve; GPIO 0 engine running |
| VCU | 0 RPM | GPIO 0 engine running |

ADC channel 0 converts temperature with a documented linear mapping and 12-bit range. Raw `0` is `-40.00 degC` and raw `4095` is `150.00 degC`:

`raw = round((temperature_c + 40) / 190 * 4095)`, clamped to `[0, 4095]`

`temperature_c = -40 + raw / 4095 * 190`

ADC channel 1 maps `0` rpm to raw `0` and `8000` rpm to raw `4095`:

`raw = round(rpm / 8000 * 4095)`, clamped to `[0, 4095]`

`rpm = raw / 4095 * 8000`

Invalid channels fail closed.

## Timing and inspection

P1 sensor values are sampled when the plant updates the HAL at tick step 3. Later milestones may add timestamped interrupt events. Register-accurate emulation is out of P1 and must be labeled separately if added.

## Acceptance for P1

- Firmware logic can read synthetic temperature through ADC channel 0 and write a PWM actuator.
- Two contexts do not observe each other's PWM or CAN state.
- The HAL can be tested without a browser.
