# M03 — Engine ECU

## Responsibility

Run local engine control, observe temperature through the HAL, latch critical faults, and publish educational CAN frames.

## Boundary

The Engine ECU uses one HAL context. It does not step the plant, own the simulation clock, or write storage. Other ECUs are out of P1.

## States

| ID | Name |
| --- | --- |
| 0 | `INITIALIZING` |
| 1 | `STANDBY` |
| 2 | `RUNNING` |
| 3 | `WARNING` |
| 4 | `FAULT` |
| 5 | `SHUTDOWN` |

## Events

- `InitComplete`
- `StartCommand`
- `StopCommand`
- `ShutdownCommand`
- `ClearFaultCommand`
- `ResetCommand`
- `TemperatureObserved`
- `SensorInvalid`

`TemperatureObserved` is produced by the control task after an ADC read. `CoolingLoss` is not an ECU event.

## Guards and thresholds

- Warning threshold: temperature `>= 105.00 degC`
- Critical threshold: temperature `>= 115.00 degC`
- Recovery temperature: temperature `<= 100.00 degC`
- Sensor sample is invalid if the HAL read fails or the converted temperature is outside `[-40.00, 150.00]`

## Transition table

| Current | Event | Guard | Next | Action |
| --- | --- | --- | --- | --- |
| `INITIALIZING` | `InitComplete` | Sensor valid | `STANDBY` | Clear live fault code to `NONE` |
| `INITIALIZING` | `SensorInvalid` | none | `FAULT` | Latch `SENSOR_INVALID` |
| `STANDBY` | `StartCommand` | No latched fault | `RUNNING` | Enable running outputs |
| `STANDBY` | `ShutdownCommand` | none | `SHUTDOWN` | Disable outputs |
| `RUNNING` | `TemperatureObserved` | `temp >= 105` and `temp < 115` | `WARNING` | Set `OVERTEMP_WARNING` |
| `RUNNING` | `TemperatureObserved` | `temp >= 115` | `FAULT` | Latch `OVERTEMP_CRITICAL`; disable running outputs |
| `RUNNING` | `SensorInvalid` | none | `FAULT` | Latch `SENSOR_INVALID`; disable running outputs |
| `RUNNING` | `StopCommand` | none | `STANDBY` | Disable running outputs |
| `RUNNING` | `ShutdownCommand` | none | `SHUTDOWN` | Disable outputs |
| `WARNING` | `TemperatureObserved` | `temp <= 100` | `RUNNING` | Clear warning code |
| `WARNING` | `TemperatureObserved` | `temp >= 115` | `FAULT` | Latch `OVERTEMP_CRITICAL`; disable running outputs |
| `WARNING` | `StopCommand` | none | `STANDBY` | Disable running outputs |
| `WARNING` | `ShutdownCommand` | none | `SHUTDOWN` | Disable outputs |
| `FAULT` | `TemperatureObserved` | any temperature | `FAULT` | Keep latched fault; do not resume |
| `FAULT` | `ClearFaultCommand` | `temp <= 100` and sensor valid and critical condition absent | `STANDBY` | Clear latched fault |
| `FAULT` | `ClearFaultCommand` | recovery guard false | `FAULT` | Reject clear; keep latch |
| `FAULT` | `StopCommand` | none | `FAULT` | Remain latched |
| `FAULT` | `ShutdownCommand` | none | `SHUTDOWN` | Disable outputs; latch remains recorded |
| `FAULT` | `ResetCommand` | none | `INITIALIZING` | Clear latch and restart initialization |
| any | `ResetCommand` | none | `INITIALIZING` | Clear live commands and restart initialization |
| `SHUTDOWN` | `ResetCommand` | none | `INITIALIZING` | Restart initialization |

Unlisted pairs are ignored and leave the state unchanged.

## Tasks

P1 used a deterministic cooperative simulation. P4 runs the same Engine ECU work in FreeRTOS POSIX host tasks, released by the laboratory tick in the ADR-0004 order. That target is not a Cortex-M emulator and it is not preemptive hard real-time evidence.

| Task | Period | Work |
| --- | --- | --- |
| Sensor acquisition | 20 ms | Read ADC channel 0 and store the latest sample |
| Engine control | 10 ms | Evaluate the state machine from the latest sample and write PWM |
| CAN publication | 100 ms | Publish frame `0x100` if the subscriber path accepts or drops without blocking |
| Diagnostics | 1000 ms | Refresh diagnostic counters |

If no sample has been acquired yet, control uses `SensorInvalid`.

## PWM policy

- `RUNNING` and `WARNING`: cooling PWM follows a documented linear map of temperature; throttle PWM follows the last throttle command.
- `FAULT`, `STANDBY`, `INITIALIZING`, and `SHUTDOWN`: throttle PWM is 0. Cooling PWM may remain non-zero in `FAULT` so the plant can cool, but the Engine ECU must not treat cooling as an automatic fault clear.

## Acceptance for P1

- The ECU moves through the documented states.
- Cooling loss raises plant temperature; the ECU enters `WARNING` then `FAULT` from ADC samples.
- `FAULT` stays latched after temperature recovers until clear or reset succeeds.
- Control steps continue when the CAN subscriber is disconnected or the queue is full.
