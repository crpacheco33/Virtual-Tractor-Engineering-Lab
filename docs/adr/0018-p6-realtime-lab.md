# ADR-0018: P6 real-time execution lab

- Status: Accepted
- Date: 2026-12-29

## Context

P6 requires repeatable scheduling experiments with explicit clock domains. The architecture forbids claiming hard real-time performance from simulation or treating a measured maximum as WCET. The default profile remains unprivileged. This host is `PREEMPT_DYNAMIC`, not `PREEMPT_RT`. `SCHED_FIFO` and `SCHED_RR` are denied to the unprivileged account. CPU affinity is available.

ADR-0004 keeps simulation time as the laboratory clock. Host measurements must not be mixed with simulation timestamps.

## Decision

- A deterministic fixed-priority scheduler model produces READY, RUNNING, and BLOCKED events on the simulation clock. Its provenance is `simulated`.
- Native experiments measure POSIX threads with `CLOCK_MONOTONIC`. Default measurements use `SCHED_OTHER`. CPU affinity is used only when the capability check succeeds.
- `SCHED_FIFO`, `SCHED_RR`, native priority inversion, and `PREEMPT_RT` run only when the host grants them. Otherwise the result is skipped. A skipped native feature is never replaced by a simulated native number.
- Priority inversion is always available as a deterministic model. The native comparison requires `SCHED_FIFO` and `PTHREAD_PRIO_INHERIT`.
- FreeRTOS POSIX host traces record host-monotonic durations of laboratory-released Engine tasks. Those traces are `native_observed` and are not simulation time.
- Every native report sets `wcet_claimed` to false. Observed maximum latency is not a proven WCET.
- Experiments are finite, use a watchdog, and are started explicitly. The default suite does not enable unrestricted real-time scheduling.

## Consequences

- The Task Timeline view can show model events, capability skips, native reports, and FreeRTOS host traces from the backend.
- A later `PREEMPT_RT` or privileged RT job can fill the skipped rows without changing the clock-domain rules.
- ADR-0019 records the later scheduler, inversion, worker, and FreeRTOS experiment upgrades.
