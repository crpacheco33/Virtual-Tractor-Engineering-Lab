# ADR-0014: SQLite baseline storage

- Status: Accepted
- Date: 2026-12-28

## Context

The host has a SQLite runtime library but no development headers. The build must stay offline and unprivileged.

## Decision

- P2 vendors the SQLite 3.55.0 amalgamation under `third_party/sqlite/`.
- Storage implements `append_batch()`, `query_range()`, `flush()`, and `health()`.
- Telemetry rows are indexed by run ID, signal/source, and simulation time.
- The writer queue capacity is 1024 records. Overflow drops the newest record and increments a drop counter.
- If storage is unavailable, append fails, the queue stays bounded, and the ECU control loop continues.
- SPDK remains a later isolated experiment.

## Consequences

- Recorded runs survive process restart and can be queried by run ID and time range.
- Default tests write SQLite files under the build or temporary directory. They never open the developer system disk as a raw device.
