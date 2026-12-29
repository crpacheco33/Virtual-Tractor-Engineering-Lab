# ADR-0019: P6 real-time execution lab upgrade

- Status: Accepted
- Date: 2026-12-29

## Context

The first P6 laboratory labeled simulation and host measurements honestly, but the scheduler model used a hard-coded task set, priority-inversion waits were constants, native experiments ran on the HTTP thread, and the capability probe mutated scheduler state. The upgrade keeps the unprivileged default profile and the ADR-0004 Engine lockstep path.

## Decision

- The deterministic scheduler is configurable. Deadline misses are recorded once per job when a job is unfinished at its deadline, replaced while unfinished, or completed after its deadline.
- Simultaneous releases and equal-priority selection use higher priority, then task name, then stable id.
- Priority inversion is a mutex simulation. Waiting times come from MutexWait and MutexAcquire events.
- Native experiments run on a dedicated worker. `POST /realtime/run` starts work asynchronously. Snapshot requests do not change scheduler policy or CPU affinity.
- Capability detection is read-only. Policy and affinity changes happen only inside an experiment and are restored on every exit path.
- Native reports include documented latency statistics. Observed maximum latency is not WCET.
- Independent FreeRTOS scheduling experiments run in `p6_freertos_experiment`. Engine lockstep traces remain a separate observation.
- The dashboard labels SIMULATED, FREERTOS HOST, NATIVE LINUX, and SKIPPED results from backend payloads.

## Consequences

- Default tests still skip FIFO, RR, native inversion, and PREEMPT_RT when the host does not grant them.
- FreeRTOS host experiment timestamps are POSIX-port observations, not Cortex-M timing.
- A later privileged RT job can fill skipped native rows without changing the clock-domain rules.
