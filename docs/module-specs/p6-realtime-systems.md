# P6 — Real-time systems

## Scope

P6 is the real-time execution lab: a configurable deterministic scheduler, mutex-based priority-inversion simulation, unprivileged native measurements, a FreeRTOS host experiment process, and FreeRTOS Engine lockstep traces.

## Clock domains

| Result | Clock | Provenance |
| --- | --- | --- |
| Scheduler model events | Simulation nanoseconds | `simulated` |
| Modeled priority inversion | Simulation nanoseconds | `simulated` |
| Native latency, jitter, deadline misses | Host monotonic | `native_observed` |
| FreeRTOS Engine lockstep traces | Host monotonic | `native_observed` |
| FreeRTOS scheduling experiment | Host monotonic | `freertos_host` |

Do not subtract simulation timestamps from host timestamps. Observed maximum latency is not WCET.

## Metric definitions

- Wakeup latency: `start_ns - release_ns`, or 0 if the wakeup is not after the intended release.
- Execution duration: `completion_ns - start_ns`.
- Minimum, average, median, and maximum latency: computed from the collected wakeup-latency samples.
- P95, P99, P99.9: nearest-rank percentiles of the sorted latency samples. With the default 20 samples, P99.9 is a weak estimate.
- Jitter: sample standard deviation of wakeup latency. `jitter_range_ns` is `max - min`.
- Deadline miss, native: `completion_ns > release_ns + period`.
- Deadline miss, model: a job is unfinished at `time >= deadline`, is replaced while unfinished, or completes after its deadline. Each job is counted once.
- CPU utilization: sum of sample execution times divided by experiment wall time.
- Modeled inversion wait: HighWaiter MutexAcquire time minus MutexWait time.

## Capability and skips

Capability detection is read-only. Snapshot requests do not call `pthread_setschedparam` or change affinity. `SCHED_FIFO` and `SCHED_RR` are treated as unavailable when `RLIMIT_RTPRIO` is 0. The experiment then skips those policies with an explicit reason. PREEMPT_RT is detected from `/sys/kernel/realtime`.

## Experiments

- Named scheduler scenarios: `feasible`, `overload`, `equal_priority`.
- Modeled inversion runs LowHolder, HighWaiter, and MediumCpu with and without inheritance.
- Native `SCHED_OTHER` and optional CPU 0 affinity use absolute `CLOCK_MONOTONIC` releases.
- Native inversion runs only if FIFO can be applied.
- FreeRTOS scheduling experiments run in a child process and record queues, semaphores, mutexes, notifications, timers, and periodic tasks.

## Acceptance

- The model timeline is reproducible, including preemption and overload misses.
- Inversion waits come from simulated events.
- Native experiments start asynchronously and restore policy and affinity.
- FIFO and PREEMPT_RT tests skip when unavailable.
- The UI shows backend capability, model events, native histograms, and provenance labels.
