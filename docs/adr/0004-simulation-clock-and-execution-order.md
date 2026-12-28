# ADR-0004: Simulation clock and execution order

- Status: Accepted
- Date: 2026-12-28

## Context

Replay and fault experiments require a deterministic order when several tasks, sensor updates, and CAN publications share a tick. Mixing host time into simulation time would make traces depend on machine load.

## Decision

- Simulation time is `uint64_t` nanoseconds.
- The default step is 10 ms (`10'000'000` ns) and is configurable.
- Simulation time advances only when the orchestrator steps the laboratory.
- Host monotonic time measures real durations. UTC is used only for human-readable logs and run metadata.
- Timestamps from different clock domains are not subtracted.
- Each tick executes in this fixed order:
  1. Latch inputs, fault injections, and reset requests.
  2. Step the plant.
  3. Update virtual sensors.
  4. Run due tasks in order: sensor acquisition, engine control, CAN publication, diagnostics.
  5. Latch actuator outputs.
  6. Deliver CAN frames published in this tick to in-process subscribers.
  7. Advance simulation time by the step.
- Pause means no step occurs. Single-step advances exactly one tick.
- Task periods are educational simulation periods, not manufacturer specifications. P1 uses a labeled cooperative periodic model with no preemption claim.

## Consequences

- CLI and tests drive time explicitly.
- Optional wall-clock pacing may exist later for the UI and must not change recorded traces.
- FreeRTOS tick behavior is a later execution target and must be documented against this order, not silently substituted for it.
