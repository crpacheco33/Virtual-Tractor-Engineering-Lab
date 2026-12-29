# P6 — Real-time systems

## Scope

P6 adds the real-time execution lab: a deterministic scheduler model, unprivileged native measurements, priority-inversion comparison, and FreeRTOS POSIX host traces.

## Clock domains

| Result | Clock | Provenance |
| --- | --- | --- |
| Scheduler model events | Simulation nanoseconds | `simulated` |
| Native latency, jitter, deadline misses | Host monotonic | `native_observed` |
| FreeRTOS host traces | Host monotonic | `native_observed` |

Do not subtract simulation timestamps from host timestamps. Observed maximum latency is not WCET.

## Host capability on this machine

| Capability | Result |
| --- | --- |
| `CLOCK_MONOTONIC` | Available |
| CPU affinity | Available |
| `SCHED_FIFO` / `SCHED_RR` | Denied to the unprivileged account |
| `PREEMPT_RT` | Not active (`PREEMPT_DYNAMIC`) |

Missing native features are skipped.

## Experiments

- Deterministic model: HighControl 10 ms, MediumSense 20 ms, LowLog 40 ms, fixed-priority preemption.
- Native `SCHED_OTHER` periodic experiment: 20 cycles, 10 ms period, finite watchdog.
- Optional affinity pin to CPU 0 when permitted.
- Modeled priority inversion with and without inheritance.
- Native inversion only if `SCHED_FIFO` is available.

## Acceptance

- The model timeline is reproducible.
- The unprivileged native experiment records latency and jitter without claiming WCET.
- FIFO and PREEMPT_RT tests skip when unavailable.
- The UI shows backend capability, model events, and host traces.
