# Time model

## Clock domains

| Domain | Representation | Used for |
| --- | --- | --- |
| Simulation time | `uint64_t` nanoseconds | Scenario progression, task release, replay |
| Host monotonic time | Implementation monotonic clock | Measured durations and later scheduling experiments |
| UTC wall time | Human-readable timestamps | Logs and run metadata only |

Do not subtract timestamps from different domains. Do not use host time as simulation time.

## Tick

- Default step: 10 ms.
- Time zero is the state after `reset(seed)` and before the first step.
- After tick `n` completes, simulation time equals `n * step_ns` if the step is constant.
- Pause stops stepping. Resume continues from the frozen simulation time.
- Single-step executes one tick of the order in ADR-0004.

## Task release

A periodic task is due when `simulation_time_ns` is a multiple of its period at the start of the task phase, including time zero after reset only if the scenario explicitly steps. P1 tasks:

| Task | Period | Order in the tick |
| --- | --- | --- |
| Sensor acquisition | 20 ms | First |
| Engine control | 10 ms | Second |
| CAN publication | 100 ms | Third |
| Diagnostics | 1000 ms | Fourth |

These periods are educational simulation targets.

## Provenance

Records and observations use one of:

- `simulated` — produced by the deterministic models
- `emulated` — produced by a later emulator backend
- `native_observed` — measured from a real host process or kernel feature

Derived records keep their source provenance and document the derivation.
