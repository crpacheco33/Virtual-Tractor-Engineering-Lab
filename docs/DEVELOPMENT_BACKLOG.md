# Development backlog

P0–P7 are complete on this host. Later milestones stay listed so dependencies remain visible.

## P0 — Planning and repository foundation

| ID | Task | Depends on | Acceptance |
| --- | --- | --- | --- |
| P0-01 | Architecture plan, README, ADRs | Approval of boundaries | Documents exist in English and record the nine P0 refinements |
| P0-02 | Module specs and contracts | P0-01 | HAL, clock, state machine, CAN, RNG, and queue policies are specified with fixtures |
| P0-03 | CMake, Ninja, CTest smoke test | P0-01 | `cmake --preset dev`, `cmake --build --preset dev`, and `ctest --preset dev` succeed without privileges |
| P0-04 | P0 review | P0-02, P0-03 | User approves P0 and withholds or grants P1 |

## P1 — Deterministic tractor and Engine ECU

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P1-01 | Vendor doctest 2.5.3 with MIT license | P0-04 | Offline configure still works |
| P1-02 | Simulation clock and orchestrator tick order | P1-01 | Pause does not advance time; one step advances 10 ms; task order matches ADR-0004 |
| P1-03 | Plant model, seed, PCG32, cooling-loss fault | P1-02 | Same seed replays within tolerance; cooling loss raises temperature |
| P1-04 | HAL contexts, ADC, PWM, GPIO reject path | P1-03 | Two contexts are independent; ADC reads plant temperature |
| P1-05 | Engine ECU state machine and cooperative tasks | P1-04 | Documented transitions; FAULT latches; clear/reset guards |
| P1-06 | Virtual CAN, frame `0x100`, validation, rollover | P1-05 | Golden fixtures decode; bad DLC rejected; wrap 65535 to 0 |
| P1-07 | Bounded subscriber queue and isolation tests | P1-06 | Disconnected consumer and full queue do not block control; drops counted |
| P1-08 | CLI scenario `engine_scenario` | P1-07 | Start, throttle, frames, overheat FAULT, reset replay |

### P1 CLI acceptance

1. Reset with seed `1`.
2. Start the engine and increase throttle.
3. Observe rpm and temperature move coherently.
4. Observe periodic `0x100` frames and decode coolant temperature and rpm.
5. Inject cooling loss. The ECU reaches `FAULT` from the ADC path.
6. Recovered temperature does not clear `FAULT` until the documented clear or reset.
7. Disconnect the CAN subscriber and fill a subscriber queue. Control steps continue.
8. Reset and replay within ADR-0008 tolerances.

## P2 — Telemetry vertical slice

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P2-01 | Vendor SQLite 3.55.0 amalgamation | P1-08 | Offline build |
| P2-02 | Ingest validation, bounded queue, drop counts | P2-01 | Golden frame accepted; bad DLC rejected; overflow counted |
| P2-03 | Processing decode, units, sequence gaps | P2-02 | Golden frame yields documented signals |
| P2-04 | SQLite storage, indexes, restart query | P2-03 | Data survives reopen and query by run/time |
| P2-05 | SCC run lifecycle and acknowledgments | P2-04 | Start, pause, step, stop, reset |
| P2-06 | Localhost REST API and `lab_runtime` | P2-05 | Recorded run, restart, query |

## P3 — Interactive Firefox MVP

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P3-01 | Snapshot API, static UI serving, and running stepper | P2-06 | `/snapshot` reports live plant, ECU, frames, and SQLite health |
| P3-02 | Firefox laboratory dashboard | P3-01 | Start, throttle, inspect ECU, observe backend telemetry |
| P3-03 | Fault injection and historic query views | P3-02 | Cooling loss latches FAULT; storage query returns recorded rows |

## P4 — Embedded expansion

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P4-01 | Verify host FreeRTOS/QEMU/ARM capabilities | P1 interfaces | Missing QEMU/ARM tools skip; POSIX FreeRTOS runs |
| P4-02 | Transmission, Hydraulic, and VCU ECUs | P4-01 | HAL isolation; plant gear and valve coupling |
| P4-03 | FreeRTOS Engine ECU host target | P4-01 | Task run counts; cooling-loss FAULT still latches |
| P4-04 | Snapshot, ingest, and UI observation | P4-03 | `/snapshot` reports FreeRTOS tasks and additional frames |

## P5 — Automotive protocols

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P5-01 | Probe SocketCAN/`vcan` without requiring privileges | P2 contracts | Missing `vcan0` is skipped; `can0` is rejected |
| P5-02 | Educational J1939 subset codecs and fixtures | P5-01 | Golden PGN decode; truncated DLC rejected |
| P5-03 | UDS diagnostic and ISOBUS learning scenarios | P5-02 | FAULT DTC readable; hot clear rejected; address claim decoded |
| P5-04 | Pipeline, snapshot, and UI observation | P5-03 | Stored J1939/ISOBUS signals; UI shows backend protocol status |

## P6 — Real-time systems

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P6-01 | Probe affinity, FIFO, RR, and PREEMPT_RT | Unprivileged suite | Missing RT features skipped |
| P6-02 | Configurable scheduler, overload misses, and event-derived inversion | P6-01 | Reproducible timeline; inheritance reduces simulated wait |
| P6-03 | Async native worker, verified affinity, and documented metrics | P6-01 | Host monotonic latency/jitter; WCET not claimed |
| P6-04 | Snapshot, UI, Engine traces, and FreeRTOS experiment process | P6-03 | Task Timeline shows backend model, skips, histograms, and traces |

## P7 — Storage and distribution

| ID | Task | Depends on | Tests |
| --- | --- | --- | --- |
| P7-01 | Bounded localhost NDJSON transport | P2 contracts | Round-trip lines; queue drops stay bounded |
| P7-02 | Supervised ingest, processing, and storage children | P7-01 | `--serve` starts children; `--self-test` stays in-process |
| P7-03 | SCC heartbeats, restart, and crash isolation | P7-02 | Tractor continues if storage is killed; missed heartbeats degrade |
| P7-04 | SQLite benchmark, NVMe refusal, SPDK/QEMU skip | P7-03 | Temporary-file SQLite numbers; `/dev/nvme0n1` rejected; skip code 77 |

## Later milestones

| Milestone | Depends on | Notes |
| --- | --- | --- |
| P8 observability and CI | P3 | Prometheus, Grafana, OpenTelemetry, CI |

## Outstanding verification

- QEMU Cortex-M coupling to the host plant
- Host `PREEMPT_RT` and `SCHED_FIFO` remain unavailable to the unprivileged account on this machine
- Isolated QEMU NVMe for any future SPDK work
- Project license confirmation
