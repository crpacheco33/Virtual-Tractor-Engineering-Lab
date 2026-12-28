# M01 — Tractor Simulation Engine

## Responsibility

Simulate a simplified tractor plant and provide repeatable inputs to virtual hardware and the Engine ECU.

## Boundary

The plant owns physical state. It accepts driver inputs, actuator effects, and plant faults. It does not own ECU state, CAN publication, or telemetry storage.

## Public interface

- `step(delta_ns)`
- `set_input(EngineStart, EngineStop, Throttle, Load)`
- `read_snapshot()`
- `reset(seed)`
- `inject_fault(CoolingLoss)`
- `clear_fault(CoolingLoss)`

## Snapshot fields

| Field | Unit | P1 model |
| --- | --- | --- |
| `engine_rpm` | rpm | First-order response to throttle and load while running |
| `coolant_temperature_c` | degC | First-order thermal model with heat input and rejection |
| `engine_load` | percent | Follows the load input while running, otherwise 0 |
| `vehicle_speed_kph` | km/h | `rpm * gear_ratio` while running; educational ratios, not vehicle dynamics |
| `fuel_level_percent` | percent | Decreases slowly with rpm while running |
| `battery_voltage_v` | V | Higher while running, lower while stopped |
| `hydraulic_pressure_bar` | bar | Pump pressure scaled by the Hydraulic ECU valve command |
| `gear` | gear | Latched Transmission gear, default 1 after reset |
| `hydraulic_valve_permille` | permille | Latched Hydraulic valve command |

All fields are documented and dimensionally consistent. Unused complexity is rejected.

## P1 equations

Let `dt` be the step in seconds. After `reset(seed)` the plant is stopped: rpm 0, temperature 20.00 degC, fuel 100 percent, battery 12.4 V.

While stopped, rpm remains 0. Temperature relaxes toward 20.00 degC.

After `EngineStart`, the engine is running. Target rpm is:

`rpm_target = 800 + 22 * throttle_percent - 4 * load_percent`

clamped to `[800, 3000]`.

`rpm += (rpm_target - rpm) * min(1, dt / 0.20)`

P1 coefficients are chosen so healthy running stays below the 105.00 degC warning threshold and `CoolingLoss` can drive temperature through the 115.00 degC critical threshold.

Heat input, in degC/s:

- stopped: `heat = 0`
- running: `heat = 1.80 + 0.80 * rpm / 1000 + 1.20 * load_percent / 100`

Heat rejection:

`rejection = effective_cooling_gain * (temperature - 20)`

Base `cooling_gain` is `0.050` normally and `0.008` while `CoolingLoss` is active.

The cooling actuator scales that gain:

`effective_cooling_gain = cooling_gain * (0.25 + 0.75 * cooling_pwm_permille / 1000)`

`temperature += (heat - rejection) * dt + noise`

While the engine is running, the rpm target uses the latched throttle actuator, not a hidden driver value:

`throttle_percent = throttle_pwm_permille / 10`

`EngineStop` returns the plant to the stopped rpm target of 0. It does not reset temperature, seed state, or a latched ECU fault.

## Randomness

- Generator: PCG32, 64-bit seed from `reset(seed)`.
- Each plant step draws exactly one noise sample after the deterministic update is computed.
- Noise is uniform in `[-0.002, 0.002]` degC and is added to temperature only.
- Other snapshot fields are deterministic functions of plant state.
- Draw order must not change without a contract revision.

PCG32 output uses the 64-bit LCG `state = state * 6364136223846793005 + increment` with increment `1442695040888963407`, followed by the standard PCG XSH-RR 32-bit output function. Seeding sets increment to `(seed << 1) | 1` and advances the generator once before the first noise draw.

## Faults

`CoolingLoss` changes `cooling_gain` only. It does not write ECU state, CAN fault codes, or ADC raw values except through the resulting temperature.

## Acceptance for P1

- Same seed and ordered inputs reproduce snapshot traces within ADR-0008 tolerances.
- Throttle increase raises rpm. Cooling loss raises temperature relative to the healthy model.
- Reset restores the initial snapshot and the generator stream.
