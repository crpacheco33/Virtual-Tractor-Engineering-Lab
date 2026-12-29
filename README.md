# Virtual Tractor Engineering Lab

Virtual Tractor Engineering Lab is a local, educational simulation of agricultural tractor software and electronics. The goal is an engineering laboratory in which a developer can trace a virtual sensor reading through firmware, CAN communication, and a later telemetry pipeline, then inspect faults and recorded behavior.

This repository currently contains the **P7 storage and distribution lab**. A local browser UI operates the virtual tractor, inspects Engine, Transmission, Hydraulic, and VCU nodes, and reads live and recorded telemetry from the backend. The Engine ECU runs on a verified FreeRTOS POSIX host target. Educational J1939, UDS, and ISOBUS frames are decoded by the backend. In `--serve` mode, ingest, processing, and SQLite storage run as supervised localhost child processes.

## What this project is

- A modular simulator of simplified tractor physics and virtual hardware
- A deterministic Engine ECU model with a documented state machine
- An educational CAN contract that is original and not manufacturer-specific
- A local ingest, processing, storage, control, and Firefox laboratory path

## What this project is not

- A reproduction of commercial tractor firmware, wiring, or CAN databases
- A driving game or a production vehicle controller
- A tool for connecting to, diagnosing, or controlling a real vehicle
- A claim of automotive safety compliance or hard real-time guarantees

## Current milestone

| Milestone | Status |
| --- | --- |
| P0 — Planning and repository foundation | Complete |
| P1 — Deterministic tractor and Engine ECU | Complete |
| P2 — Telemetry vertical slice | Complete |
| P3 — Interactive Firefox MVP | Complete |
| P4 — Embedded expansion | Complete |
| P5 — Automotive protocols | Complete |
| P6 — Real-time systems | Complete, including scheduler, inversion, native, and FreeRTOS host experiments |
| P7 — Storage and distribution | Complete on this host: supervised pipeline processes, SQLite benchmark, SPDK and QEMU NVMe skipped |
| P8 and later | Not started |

P1–P3 are the first usable release. P4 adds additional ECUs and a verified FreeRTOS POSIX host target. P5 adds an educational J1939 subset, selected UDS/ISOBUS learning scenarios, and an optional SocketCAN adapter. P6 adds scheduler modeling and native timing experiments. P7 runs ingest, processing, and storage as child processes and documents SQLite results. Missing `vcan`, QEMU, ARM, `SCHED_FIFO`, `PREEMPT_RT`, or SPDK support is reported as skipped. The system NVMe disk is never opened.

## Documentation

- [ARCHITECTURE_PLAN.md](ARCHITECTURE_PLAN.md) — architecture, modules, milestones, and P0 refinements
- [docs/adr/](docs/adr/README.md) — Architecture Decision Records
- [docs/module-specs/](docs/module-specs/README.md) — module responsibilities, interfaces, and boundaries
- [common/contracts/](common/contracts/README.md) — versioned schemas and golden fixtures
- [docs/DEVELOPMENT_BACKLOG.md](docs/DEVELOPMENT_BACKLOG.md) — milestone backlog with acceptance criteria

All documentation, comments, ADRs, and commit messages are written in English.

## Prerequisites

Default development and tests run without administrative privileges.

Required host tools:

- CMake 3.21 or newer
- Ninja
- A C++17 compiler (GCC or Clang)
- CTest (provided with CMake)
- Node.js and npm, to build the Firefox UI
- Mozilla Firefox, to operate the laboratory

On Ubuntu, the C++ tools can be installed once with the distribution packages `cmake`, `ninja-build`, and `g++`. Node.js, npm, and Firefox are needed to build and operate the laboratory UI. After the C++ toolchain is installed, configure, build, and CTest need no administrative privileges.

Optional later tools such as SocketCAN/`vcan`, `SCHED_FIFO`, QEMU, and SPDK are out of the default profile. Missing capabilities must be reported as skipped, not simulated as native results.

The C++ build vendors doctest 2.5.3, the SQLite 3.55.0 amalgamation, and FreeRTOS-Kernel V11.3.3. Configure, compile, and CTest do not require network access. The first `npm install` for the UI uses the committed lockfile and may need network access unless `web-interface/node_modules` is already present.

## Build and test

From the repository root:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The `dev` preset configures a Debug Ninja build with C++17 and compiler warnings treated as errors. Sanitizers stay off in the default profile because the verified FreeRTOS POSIX port is incompatible with the current ASan signal interceptors on this host. An optional `sanitize` preset remains available and is not the FreeRTOS verification profile.

Run the P1 CLI scenario with:

```bash
./build/dev/engine_scenario
```

Run the P2 recorded pipeline self-test with:

```bash
./build/dev/lab_runtime --self-test --db /tmp/vtel-run.sqlite
```

Build the Firefox UI, then serve the laboratory on localhost:

```bash
cd web-interface
npm install
npm run build
cd ..
./build/dev/lab_runtime --serve --port 8080 --db /tmp/vtel-run.sqlite --ui web-interface/dist
```

Open `http://127.0.0.1:8080` in Firefox. The UI reads live values from `/snapshot` and recorded values from the SQLite telemetry query.

## License

The project license is **pending confirmation**. MIT is the proposed license. Do not treat the repository as MIT-licensed until that confirmation is recorded in [docs/adr/0011-project-license-pending.md](docs/adr/0011-project-license-pending.md).

Third-party code, when added, will be vendored with a pinned version and its original license preserved. The build will continue to work offline.
