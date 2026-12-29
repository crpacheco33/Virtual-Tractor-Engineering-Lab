# Virtual Tractor Engineering Lab
## General Architecture and Implementation Plan

**Status:** P7 storage and distribution with supervised localhost pipeline processes  
**P0 refinements:** See Section 11 and `docs/adr/`
**Target environment:** Ubuntu Linux (x86-64), Mozilla Firefox, local development  
**Primary languages:** C++17, C for firmware, TypeScript/React for the web interface  
**Initial scope:** A fully local, educational simulator of an agricultural tractor's internal software and electronics, with no required hardware purchases or cloud services.

---

## 1. Project vision

Build an interactive engineering laboratory that allows a software engineer to explore, operate, inspect and experiment with the internal architecture of a modern agricultural tractor.

The project will combine embedded firmware, virtual hardware, real-time scheduling, automotive communication, asynchronous telemetry ingestion, distributed system management, high-performance storage and observability.

The architectural inspiration is a distributed telemetry platform: independent ingest, processing, storage and control-plane components. The tractor and its virtual ECUs replace conventional network traffic generators. The goal is not to reproduce proprietary tractor software or hardware designs, but to develop an original learning environment using relevant industry technologies and engineering principles.

### Primary objectives

- Explore each engineering module independently in **Laboratory Mode**.
- Connect the same modules in an end-to-end tractor scenario in **System Integration Mode**.
- Understand the complete path from a virtual sensor to firmware, CAN communication, telemetry ingestion, storage and visual analysis.
- Reaffirm existing high-performance C++ and Linux systems engineering skills.
- Develop practical skills in embedded firmware, RTOS, hardware abstraction, automotive protocols and real-time systems.
- Expose real component behavior where possible instead of relying exclusively on scripted UI animations.
- Keep all mandatory development and validation possible without buying physical equipment.

### Non-goals

- Reproduce a commercial tractor's proprietary firmware, interface, CAN database or internal wiring.
- Build a driving game or production-ready vehicle controller.
- Control, diagnose or connect to a real vehicle.
- Claim compliance with automotive safety standards or hard real-time guarantees based on virtual tests.
- Require every target technology to work in the first release.

---

## 2. Architectural principles

1. **Modularity:** Every subsystem has clear interfaces, responsibilities, tests and documentation.
2. **Separation of planes:** Keep simulation, embedded execution, telemetry, management and presentation separate.
3. **Incremental distribution:** Start with a small number of runnable processes; split modules into independent services as interfaces stabilize.
4. **Transport abstraction:** A module should not depend on whether its neighbor uses an in-process queue, a local socket, SocketCAN or a future network transport.
5. **Replaceable backends:** Software simulation, hardware emulation and native execution should be replaceable through explicit adapters.
6. **Control-loop independence:** Telemetry overload, storage failure and UI failure must not block embedded control logic.
7. **Observable execution:** Important behavior is instrumented and visible in the UI.
8. **Reproducible experimentation:** The deterministic simulator supports a fixed time step, explicit inputs and a configurable random seed.
9. **Local-first execution:** Normal startup must not require administrative privileges, physical devices or cloud accounts.
10. **Evidence over animation:** Distinguish simulated values, emulated state and observations from real host processes.

---

## 3. System architecture

The system is organized into six logical planes.

| Plane | Responsibility | Main components |
| --- | --- | --- |
| Simulation | Model tractor physics and inject virtual sensor inputs. | Tractor Simulation Engine, Virtual Hardware |
| Embedded | Execute control logic, firmware, drivers and local state machines. | ECU Nodes, FreeRTOS integration |
| Data | Receive, transform and persist telemetry. | Virtual CAN, Ingest Node, Processing Node, Storage Node |
| Control | Manage nodes, configurations, experiment lifecycle and faults. | System Control Center (SCC) |
| Observability | Expose metrics, traces, experiment results and system health. | Real-Time Lab, Prometheus, Grafana, OpenTelemetry |
| Presentation | Provide the interactive engineering laboratory. | API Gateway, Web UI |

### Conceptual data flow

```mermaid
flowchart LR
    Plant["Tractor model / sensors"] --> HAL["Virtual hardware / HAL"]
    HAL --> ECU["ECU firmware / tasks"]
    ECU -->|Virtual actuator outputs| Plant
    ECU --> Bus["Virtual CAN / J1939"]
    Bus --> Ingest["Ingest Node"]
    Ingest --> Processing["Processing Node"]
    Processing --> Storage["Storage Node"]
    Processing --> Live["Live telemetry stream"]
    Storage --> API["API Gateway"]
    Live --> API
    SCC["SCC / Control Plane"] --> Plant
    SCC --> ECU
    SCC --> Ingest
    SCC --> Processing
    SCC --> Storage
    API --> SCC
    API --> UI["Firefox Web Interface"]
```

Observability spans all nodes. The plant-to-ECU-to-plant feedback loop stays independent of telemetry persistence. The SCC controls experiments and node lifecycle; it is not the engine's real-time scheduler.

---

## 4. Module specifications

### M01 — Tractor Simulation Engine

**Responsibility:** Simulate a simplified but meaningful physical tractor and provide repeatable inputs to the embedded software.

- Model engine RPM, temperature, engine load, vehicle speed, fuel level, battery voltage and hydraulic pressure.
- Accept virtual driver inputs such as engine start/stop, throttle and load.
- Use an explicit fixed simulation time step, initially proposed as 10 ms; keep it configurable.
- Provide scenario execution, deterministic random noise, fault injection and reset to a known state.
- Model sensor readings and actuator effects through the Virtual Hardware interface.
- Keep physics models deliberately simple, documented and dimensionally consistent.

**Public interface:** `step(delta)`, `set_input()`, `read_snapshot()`, `reset(seed)`, `inject_fault()`.

**Acceptance:** Given the same seed and ordered inputs, repeated runs produce equivalent model traces within documented numerical tolerances. A running engine responds coherently to load and throttle, and simulated faults are observable.

### M02 — Virtual Hardware and HAL

**Responsibility:** Provide a hardware abstraction that can be exercised by firmware without direct physical hardware.

- Implement interfaces for GPIO, ADC, PWM, digital timers, interrupts and a CAN controller.
- Later add SPI, I2C, UART, DMA, memory-mapped registers and peripheral-specific behavior.
- Connect sensor and actuator APIs to the tractor model.
- Provide a native software backend first; evaluate an emulated backend using QEMU-compatible ARM Cortex-M targets later.
- Support timestamped interrupt/peripheral events and inspectable device state.
- Distinguish abstract educational peripheral models from actual emulated device registers.

**Public interface:** `adc_read(channel)`, `gpio_read/write()`, `pwm_set()`, `register_interrupt()`, `can_send/receive()`.

**Acceptance:** Firmware logic can read a synthetic temperature through an ADC model and actuate a virtual output. The same hardware-facing interface can be tested without a browser.

### M03 — Embedded ECU Nodes

**Responsibility:** Implement modular electronic control units with independent local control logic.

| ECU | Scope | Priority |
| --- | --- | --- |
| Engine ECU | Engine state, RPM, temperature, operating limits, fault reporting. | MVP |
| Vehicle Control Unit (VCU) | Coordinated operating state and input routing. | Next |
| Transmission ECU | Gear and virtual torque/velocity coordination. | Next |
| Hydraulic ECU | Pressure and virtual valve control. | Next |
| Steering ECU | Steering angle and feedback. | Later |
| Implement ECU | Agricultural implement interaction and simplified ISOBUS experiments. | Later |

Each ECU should contain:

```text
Application logic / finite state machines
             |
Task and timing abstraction / FreeRTOS backend
             |
Protocol and diagnostic adapters
             |
Hardware Abstraction Layer (HAL)
             |
Virtual or emulated peripherals
```

- Define states: INITIALIZING, STANDBY, RUNNING, WARNING, FAULT and SHUTDOWN.
- Document permitted transitions, triggering events and actions.
- Put reusable application logic in portable C/C++; avoid tying the state machine to one RTOS.
- Implement a deterministic native task model in the first milestone, explicitly labeled as a simulation. Integrate a real FreeRTOS firmware execution target in a later milestone.
- Introduce task priorities, queues, mutexes, timers, watchdogs and interrupt handling progressively.
- Treat ECU critical processing and telemetry publication as separate responsibilities.

**Initial illustrative task periods:** engine control 10 ms, sensor acquisition 20 ms, CAN telemetry 100 ms and diagnostics 1000 ms. These are educational targets, not real manufacturer specifications.

**Acceptance:** An Engine ECU moves through defined states, responds to temperature faults, produces telemetry and continues its control steps when the telemetry pipeline is unavailable.

### M04 — Virtual Automotive Network

**Responsibility:** Connect ECUs and the gateway using a transport-neutral representation of automotive messages.

- Begin with an in-process virtual CAN bus that can be exercised without root access.
- Model bounded queues, message IDs, payload bytes, reception, predefined drops and delays.
- Add a Linux SocketCAN adapter using a configured virtual CAN interface (`vcan`) where supported.
- Add a documented, educational subset of J1939 message encoding/decoding, followed by selected diagnostic concepts with UDS and ISOBUS.
- Later implement explicit arbitration, bus load and timing models as educational experiments if needed.
- Do not imply that vcan itself reproduces physical bus arbitration, propagation or electrical errors.
- Never send messages to real hardware or require access to manufacturer CAN databases.

**Public interface:** `send(frame)`, `subscribe(filter)`, `receive()`, `configure_fault()`.

**Acceptance:** Two endpoints exchange known synthetic CAN frames; an automated test detects malformed frames and injected message drops. Protocol tests include known, documented educational vectors.

### M05 — Ingest Node

**Responsibility:** Receive automotive frames and normalize transport metadata into a telemetry ingestion stream.

- C++17 and Boost.Asio for asynchronous transport/event handling.
- Frame validation, reception timestamps, source identification and sequence tracking.
- Bounded reception queues; explicit backpressure and drop accounting.
- Capture ingest throughput, queue depth, errors and observed latency.
- Keep protocol decoding and persistence in downstream modules.
- Explore thread affinity, lock-free or single-producer/single-consumer queues only after a baseline implementation and measurements exist.
- DPDK is an optional later Ethernet ingestion experiment, not a CAN driver or an MVP dependency.

**Public interface:** Frame transport adapter in; validated raw record stream out.

**Acceptance:** A synthetic burst is ingested, invalid frames are rejected, overload does not grow memory without bound, and dropped records are counted.

### M06 — Processing and Enrichment Node

**Responsibility:** Transform raw records into meaningful signals, derived values and diagnostic events.

- Decode versioned message definitions and validate signal ranges/units.
- Add ECU identity, signal name, unit, quality and source metadata.
- Generate derived metrics, simple aggregations and threshold events.
- Preserve source sequence, run ID and time-domain metadata.
- Publish normalized records to storage and a bounded live stream.
- Support extension through decoder and processor interfaces rather than hard-coded UI logic.

**Public interface:** Raw records in; normalized signal, event and aggregate records out.

**Acceptance:** A known frame produces the expected signal and units; invalid data is flagged; missing or reordered frames are detectable; a disconnected live UI does not stop storage.

### M07 — Storage Node

**Responsibility:** Persist and retrieve telemetry, events and experiment results through a replaceable storage backend.

- Start with a real SQLite storage backend, accessed through a dedicated writer and bounded queue.
- Expose a stable `StorageEngine` interface: `append_batch()`, `query_range()`, `flush()`, `health()`.
- Use indexes for run ID, signal/source and time range; document data retention and overflow behavior.
- Later implement an SPDK-backed experimental storage engine using async I/O, owned queue pairs, pollers/reactors and explicitly managed buffers.
- Define storage format, alignment, indexing and recovery semantics before implementing the SPDK backend; do not assume SQLite can transparently use a raw SPDK device.
- Benchmark the baseline and SPDK backend under comparable workloads, clearly documenting their different durability semantics.
- Use Hugepages, VFIO and QEMU NVMe only in opt-in development profiles with an isolated, disposable device. Never bind or overwrite the developer's system disk.

**Acceptance:** MVP data survives a clean restart and is queryable by run ID and time range. Later SPDK milestones demonstrate read/write correctness and recovery on a dedicated test device and publish benchmark methodology.

### M08 — System Control Center (SCC)

**Responsibility:** Manage the lifecycle and configuration of the distributed engineering laboratory.

- Manage runs, scenarios and node inventory.
- Provide start, pause, resume, single-step, stop and reset operations.
- Track node registration, heartbeat, lifecycle states, health and configuration revision.
- Coordinate fault injection, scenario parameters and experiment results.
- Use request IDs for traceability; document command acknowledgment and failure behavior.
- Provide explicit control/data plane separation and a well-defined health model.
- Initially communicate over loopback; add authenticated node communication and TLS/mTLS with OpenSSL as a later, opt-in learning milestone.
- Never include secrets or certificates with private keys in source control.

**Node states:** CREATED, STARTING, READY, RUNNING, DEGRADED, STOPPING, STOPPED, FAILED.

**Acceptance:** The SCC can start a new run, pause and reset it, report failures and restart its own test nodes. Losing the SCC must not be treated as permission to drive an uncontrolled virtual actuator.

### M09 — Real-Time Execution Lab

**Responsibility:** Expose and compare scheduling behavior without claiming hard real-time performance from simulation.

Two distinct experiment families:

1. **Deterministic scheduler model:** visualizes READY, RUNNING, BLOCKED and other task states, priorities, preemption, scheduling policies and deadlines.
2. **Native execution experiments:** measure Linux POSIX threads using normal scheduling, SCHED_FIFO, SCHED_RR, affinity and, when available, PREEMPT_RT.

Add FreeRTOS task tracing once a supported firmware execution environment is verified.

- Capture release time, actual start, completion, execution duration, observed deadline misses and jitter.
- Compare priority inversion with and without appropriate priority-inheritance synchronization.
- Use finite-duration experiments, watchdog/timeouts, conservative resource limits and explicit permission checks for elevated scheduler policies.
- Never enable unrestricted real-time scheduling by default. Report unsupported privileges/kernel capabilities rather than silently simulating a native result.
- Label host-observed metrics separately from model-derived timing. Measured maximum latency is not a proven WCET.

**Acceptance:** A reproducible experiment produces a task timeline and timing report. The normal test suite works without elevated privileges, while unavailable native real-time features are clearly reported as skipped.

### M10 — Observability Platform

**Responsibility:** Expose health, performance and traceability across the system.

- Structured logs containing node ID, run ID, event type and sequence.
- Metrics: ingress/processing rates, queue depth, dropped records, storage operation latency, node availability and CPU usage.
- Experiment metrics: scheduling latency, jitter, deadline misses and measured execution time.
- Prometheus and Grafana integration after basic counters exist.
- OpenTelemetry traces for selected pipeline operations; avoid unnecessary overhead or unbounded labels.
- Use sampled/bounded instrumentation for high-throughput and timing-sensitive experiments.

**Acceptance:** A failed or overloaded component is distinguishable through logs, metrics and the system topology view. Metrics have documented units and origin.

### M11 — API Gateway and Web Interface

**Responsibility:** Provide a local, unified laboratory accessible from Firefox.

- React + TypeScript, with Vite as the proposed development environment.
- REST for experiment commands and node management.
- WebSocket for bounded live telemetry, topology status and task traces.
- GraphQL as a later query facade for historic telemetry and metadata if it adds value; do not implement redundant APIs in the MVP.
- Browser communicates with the API, never directly with firmware, raw storage or privileged hardware controls.
- Bind development API to localhost by default and validate all commands.
- Keep an original visual identity; the tractor cutaway is an educational illustration, not a proprietary manufacturer's service diagram.

**Main views:**

| View | Function |
| --- | --- |
| Tractor View | Interactive tractor illustration, live signals, start/stop, input controls. |
| ECU Inspector | Select an ECU; inspect state, tasks, firmware/peripheral information. |
| RTOS Scheduler | Task timeline, priorities, preemption, jitter and deadline misses. |
| Hardware Inspector | Registers/peripherals where supported, or explicitly labeled model state. |
| CAN Analyzer | Frames, IDs, decoded signals, rates and simulated faults. |
| System Topology | Nodes, connections, SCC state and data flow. |
| Storage Inspector | Backend health, historic telemetry, queue depth, later SPDK metrics. |
| Fault Injection | Run controlled virtual faults with clear recovery/reset actions. |
| Performance Dashboard | Metrics, experiment comparisons and exported traces. |

**Acceptance:** Firefox can operate the virtual tractor, inspect the Engine ECU, observe real backend-generated telemetry, inject a virtual fault and query recorded data. The UI identifies disconnected nodes and stale values instead of fabricating live measurements.

---

## 5. Shared contracts and time semantics

Create versioned schemas in `common/contracts/`. Commit a few golden fixtures and use them on both backend and frontend.

### Proposed normalized telemetry record (illustrative JSON)

```json
{
  "schema_version": 1,
  "run_id": "run-001",
  "source_id": "engine-ecu-01",
  "sequence": 42,
  "simulation_time_ns": 1000000000,
  "signal": "engine.temperature",
  "value": 87.0,
  "unit": "degC",
  "quality": "good",
  "provenance": "simulated"
}
```

- Define raw CAN frames separately: bus ID, frame ID, frame format, payload length, payload bytes and source metadata if available.
- Define command, acknowledgment, node status and task trace schemas separately.
- Use simulation time for scenario progression and deterministic replay. Pause/step affects this clock.
- Use a host monotonic clock for measured durations and scheduling intervals. Do not subtract timestamps from different clock domains or independent hosts without a defined synchronization strategy.
- Use UTC wall time only for human-readable logs or run metadata.
- Allow provenance values that distinguish simulated, emulated and native-observed data; document derived records.
- Prevent JavaScript precision loss for 64-bit timestamps/sequence counters: use decimal strings for unbounded counters or verify values are within safe integer range at the JSON boundary.
- Apply bounded queues, size limits, schema validation and explicit overflow policies at each transport boundary.

### Initial process transport

Use a simple versioned local transport, such as length-delimited JSON or bounded newline-delimited JSON over loopback TCP, for low-rate cross-process messages. Use typed in-process interfaces inside a process. Choose one framing protocol and document it before implementing the first endpoint. Do not introduce Kafka, DPDK, a custom binary protocol or a message broker merely to make the system look distributed.

---

## 6. Repository organization

```text
virtual-tractor-lab/
├── README.md
├── ARCHITECTURE_PLAN.md
├── CMakeLists.txt
├── CMakePresets.json
├── common/
│   ├── contracts/
│   ├── transport/
│   ├── time/
│   └── observability/
├── tractor-simulator/
├── virtual-hardware/
├── embedded/
│   ├── common/
│   ├── engine-ecu/
│   ├── vehicle-control-unit/
│   ├── transmission-ecu/
│   └── hydraulic-ecu/
├── communication/
│   ├── virtual-can/
│   ├── socketcan/
│   ├── j1939/
│   └── diagnostics/
├── ingest-node/
├── processing-node/
├── storage-node/
│   ├── sqlite/
│   └── spdk/
├── control-center/
├── realtime-lab/
├── api-gateway/
├── web-interface/
├── observability/
├── dev-setup/
├── scenarios/
├── tests/
│   ├── integration/
│   └── contract/
├── benchmarks/
└── docs/
    ├── adr/
    ├── module-specs/
    └── experiments/
```

Every active module should have a README, public interfaces, implementation, unit tests and an owning CMake target or frontend package. Do not generate placeholder source trees containing artificial functionality simply to fill the structure.

### Recommended deployment model

**MVP:** Three native backend processes — a simulator/ECU runtime, a telemetry pipeline process (ingest + processing + SQLite modules), and an SCC/API process — plus the frontend dev server. Keep the module interfaces separate even when they are linked into one executable. Use a documented local transport for data/control crossing process boundaries.

**Expansion:** Split ingest, processing and storage into independent deployable processes; add optional service containers and fault experiments. Use Docker Compose for compatible supporting services. Run native real-time experiments and opt-in SPDK/device operations in suitable Linux environments, not automatically in privileged containers.

---

## 7. Development milestones

| Milestone | Deliverables | Exit criteria |
| --- | --- | --- |
| P0 — Planning and repository foundation | ADRs, architecture, module contracts, build choices, test strategy, issue backlog. | User approves boundaries and milestones; no application implementation yet. |
| P1 — Deterministic tractor and Engine ECU | C++17 model, HAL, native ECU task model, finite state machine, simulated CAN frames, unit tests. | CLI scenario starts engine, changes throttle, produces frames, enters FAULT on injected overheat, and resets reproducibly. |
| P2 — Telemetry vertical slice | Virtual bus transport, ingest, processing, SQLite, SCC, run management and API. | A recorded run passes through the pipeline end to end; stored data can be queried after restart. |
| P3 — Interactive Firefox MVP | Tractor view, ECU inspector, frame stream, topology, fault injection and historic chart. | User operates a local tractor run visually; all displayed values originate from backend records, not hard-coded mock metrics. |
| P4 — Embedded expansion | Additional ECUs, real FreeRTOS target, compatible emulator/host integration, hardware/driver experiments. | Firmware task behavior is observable and its relationship to the tractor model is documented and tested. |
| P5 — Automotive protocols | SocketCAN/vcan adapter, documented J1939 subset, selected UDS/ISOBUS learning scenarios. | ECU messages are decoded and diagnostic/fault cases are covered by fixtures and integration tests. |
| P6 — Real-time systems | Native scheduler experiments, CPU affinity, priority inversion and optional PREEMPT_RT comparisons. | Repeatable experiments measure and visualize latency, jitter and deadline misses with explicit clock domains and limitations. |
| P7 — Storage and distribution | Independent nodes, SCC heartbeats and failure handling, SPDK experimental backend, isolated QEMU NVMe lab. | Pipeline remains bounded under fault/overload; storage correctness and comparative benchmark results are documented. |
| P8 — Advanced engineering | Prometheus/Grafana, OpenTelemetry, opt-in mTLS, targeted performance optimization and CI. | Automated regression checks, repeatable experiment scripts, architecture documentation and portfolio-ready demos. |

### MVP definition

P1–P3 constitute the first usable release. Do not delay the MVP for FreeRTOS emulation, DPDK, SPDK, full protocol support, 3D animation, TLS, distributed discovery or PREEMPT_RT. These are important learning milestones, not preconditions for the vertical slice.

---

## 8. Testing and validation

- **Unit tests:** Plant model, state transitions, HAL, message codecs, timestamp handling and queue behavior.
- **Contract tests:** Validate producer/consumer schemas and frontend/backend fixtures.
- **Integration tests:** Run a reproducible scenario through the simulator, ingest, processing, persistence and control API.
- **Fault tests:** Inject virtual overheat, message drops, queue saturation, an unavailable storage backend and process disconnection.
- **End-to-end tests:** Start, pause, step, resume, change a virtual input, inject a fault and inspect stored telemetry using the web UI.
- **Performance tests:** Record throughput, CPU usage, average/p99 latency, observed maximum, jitter, deadline misses and queue pressure with environment and load information.
- **Build quality:** Compiler warnings, formatting, static analysis, sanitizers where compatible, automated tests and CI. Firmware and privileged/native experiment tests may require separate jobs/profiles.
- **Regression evidence:** Preserve deterministic scenario fixtures, schema versions and benchmark results. Document any behavior that remains simulated.

### First end-to-end acceptance scenario

1. Start a simulated tractor run with a known seed.
2. Start the Engine ECU and increase the virtual throttle.
3. Observe RPM and temperature moving coherently in the model.
4. Observe periodic CAN frames and decoded signals flowing through ingest and processing.
5. Inject a virtual overtemperature fault and inspect the state change.
6. Pause and resume the run; confirm simulation time semantics.
7. Temporarily make storage unavailable; confirm the embedded model can continue, queues stay bounded and failures are reported.
8. Restore storage according to the documented recovery policy; stop the run and query its persisted data.
9. Reset and replay the scenario; compare the deterministic model trace to the original run.

---

## 9. Key design decisions to validate during P0

The following are proposed decisions rather than immutable requirements. Record each accepted or rejected choice in a short Architecture Decision Record (ADR).

- C++17 and CMake/CTest for the backend; select the unit test framework and dependency strategy.
- React + TypeScript + Vite for Firefox; select charting and diagram libraries only after UI requirements are defined.
- Three-process MVP vs. a single-process bootstrap; retain transport-neutral boundaries.
- Versioned JSON framing, limits and socket architecture for local IPC.
- Simulation clock representation, scheduler model and provenance conventions.
- SQLite baseline schema and storage interface; SPDK backend is a separate experiment.
- FreeRTOS target and emulator selection: verify an actual supported target, peripheral access and integration with the host tractor model before committing to QEMU or a specific board.
- Virtual CAN vs. SocketCAN for each phase; native features must have capability checks.
- Test profiles: unprivileged default, optional emulation, optional Linux RT and isolated-device SPDK.
- Licensing and third-party dependencies: use only authorized materials; write original implementation code.
- Performance thresholds: establish reproducible baselines first, then set measurable budgets rather than inventing guarantees.

---

## 10. Instructions for Cursor AI Agent — First assignment

Use this document as the initial project specification. Start in planning mode.

1. Inspect the repository and existing files without overwriting user work.
2. Summarize the proposed architecture and identify ambiguities, dependencies and high-risk integration points.
3. Propose an incremental repository scaffold and exact P0/P1 deliverables. Do not implement later modules or import every dependency.
4. Draft an interface contract for the plant model, virtual HAL, Engine ECU, virtual CAN frames, time model and telemetry records.
5. Propose a minimal CMake build, dependency management, test framework and unprivileged Ubuntu development commands.
6. Draft the first ADRs and a task backlog with dependencies, scope, acceptance criteria and test cases.
7. Identify assumptions that require verification (especially FreeRTOS/QEMU compatibility, Linux RT permissions and SPDK virtual device access).
8. Propose a single first vertical slice: **virtual temperature sensor -> Engine ECU task/state machine -> CAN frame -> decoded signal**, with a reproducible CLI test.
9. Return the proposed plan and ask for approval before beginning implementation.

After approval, implement one small, testable milestone at a time. For every change, report the files changed, design decisions, test command/results, known limitations and the next recommended task. Prefer understandable code and explanations over generating large amounts of unverified code. Preserve the learning purpose of the project.

---

**Success criterion:** The project is an engineering lab, not just a dashboard. A user can trace a virtual sensor reading through firmware and communications into the telemetry data pipeline, inspect the processing behavior and investigate controlled faults. The project grows progressively from deterministic models to real execution and measured high-performance systems experiments.

---

## 11. P0 refinements

These refinements were accepted for the P0 foundation. They override earlier illustrative details where they conflict. Binding contracts live in `docs/adr/`, `docs/module-specs/`, and `common/contracts/`.

### 11.1 Hardware Abstraction Layer

The HAL uses C-compatible interfaces. Each virtual ECU owns an independent hardware context. Firmware never depends on process-global GPIO, ADC, PWM, timer, interrupt, or CAN state. Multiple ECU instances may coexist in one process without sharing a hidden hardware singleton.

P1 implements ADC, PWM, GPIO stubs that reject unsupported channels, and CAN send/receive against a context. SPI, I2C, UART, DMA, and register-accurate emulation remain later work.

### 11.2 Simulation clock and execution order

Simulation time is an unsigned 64-bit nanosecond counter. The default step is 10 ms and remains configurable. Simulation time advances only when the orchestrator steps the laboratory. Host execution time is measured separately with a monotonic clock and is never added to, subtracted from, or used as simulation time.

At each simulation tick the execution order is fixed:

1. Latch scenario inputs, fault injections, and reset requests for this tick.
2. Integrate the plant model for one step.
3. Update virtual sensor models from the new plant snapshot.
4. Release due ECU tasks in this order: sensor acquisition, engine control, CAN publication, diagnostics.
5. Latch actuator outputs written by ECU tasks.
6. Make CAN frames published in this tick visible to in-process subscribers.
7. Advance simulation time by the configured step.

Pause means the orchestrator does not step. Replay uses simulation time, the recorded seed, and the ordered input script.

### 11.3 State machine and fault management

Engine ECU states are `INITIALIZING`, `STANDBY`, `RUNNING`, `WARNING`, `FAULT`, and `SHUTDOWN`. Every legal transition has a documented event, guard, and action in `docs/module-specs/m03-engine-ecu.md`.

A critical fault is latched. Cooling restored or temperature falling below the threshold does not clear `FAULT` by itself. Recovery requires an explicit recovery condition or reset, as specified in that module document.

`inject_fault(CoolingLoss)` changes the plant heat-rejection model. It does not write the ECU state. The ECU observes the resulting temperature through the HAL ADC path and enters `WARNING` or `FAULT` from its own thresholds.

### 11.4 Educational CAN contract

P1 uses educational standard 11-bit frame `0x100`. It is not a manufacturer-specific frame and it is not J1939-compliant. J1939 remains a later, separately documented codec.

The contract defines state identifiers, fault codes, little-endian byte order, numeric ranges, frame validation, and 16-bit sequence rollover. See `common/contracts/README.md`.

### 11.5 Deterministic execution and replay tolerances

Randomness uses a documented PCG32 generator with an explicit 64-bit seed. Noise draws occur in a fixed order during each plant step.

Replay comparison uses exact equality for discrete fields and a combined absolute/relative tolerance for continuous fields:

`abs(a - b) <= abs_tol + rel_tol * max(abs(a), abs(b))`

P1 defaults: `rel_tol = 1e-6`; rpm `abs_tol = 0.01`; temperature `abs_tol = 0.01 degC`.

### 11.6 Backpressure and fault isolation

Every queue that crosses a module or process boundary is bounded and has an explicit overflow policy. P1 in-process CAN subscriber queues have capacity 32 and drop the newest frame while incrementing a drop counter. ECU control tasks never block on a disconnected or saturated telemetry consumer.

Future P1 tests must demonstrate that a disconnected subscriber and a saturated telemetry queue do not stop ECU control steps.

### 11.7 Dependency management and license

Third-party code will be vendored with a pinned version and its original license preserved. Configure and build steps must not require network access. P0 itself has no third-party source dependency.

The proposed project license is MIT and remains pending confirmation. The repository is not declared MIT-licensed until that confirmation is recorded.

### 11.8 Software quality and unprivileged commands

The default backend build uses C++17, CMake, Ninja, and CTest. The `dev` preset enables compiler warnings as errors and AddressSanitizer plus UndefinedBehaviorSanitizer where the compiler supports them.

Default development and test commands run without administrative privileges:

```text
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

### 11.9 Documentation language and scope

Module responsibilities, interfaces, architectural boundaries, and future integration points are documented under `docs/module-specs/`. All documentation, source comments, ADRs, and commit messages are written in English.

P0 does not create empty module source trees. Directories appear when they contain contracts, documentation, tests, or later implementation.

