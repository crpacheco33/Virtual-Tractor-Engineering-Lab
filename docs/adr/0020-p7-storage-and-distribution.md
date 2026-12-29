# ADR-0020: P7 storage and distribution

- Status: Accepted
- Date: 2026-12-29

## Context

P2–P6 ran ingest, processing, and SQLite storage inside `lab_runtime`. The architecture target for P7 is independent nodes, SCC heartbeats, failure handling, and an honest storage experiment. This host has no SPDK, no `qemu-system-x86_64`, and `HugePages_Total: 0`. The machine does have a system NVMe disk that must never be opened as a laboratory device.

## Decision

- `lab_runtime --serve` remains the Firefox and API supervisor. It starts `vtel_ingest_node`, `vtel_processing_node`, and `vtel_storage_node` as child processes.
- Children communicate over bounded newline-delimited JSON, schema version 1, on `127.0.0.1` only.
- Message types are `hello`, `heartbeat`, `frame`, `raw_record`, `telemetry`, `query`, `query_begin`, `query_end`, `health`, `flush`, `flush_done`, and `shutdown`.
- Each hop uses a bounded queue with drop-newest behavior. The ECU control loop never waits on a child.
- The storage child owns the SQLite file. `lab_runtime` queries that process over NDJSON.
- `--self-test` and module unit tests keep the in-process typed interfaces.
- SCC records per-node state, heartbeat age, restart count, and configuration revision. Missed heartbeats move a node to `DEGRADED` and then `FAILED`. A failed storage child degrades logging and does not stop the tractor.
- SQLite remains the default backend. SPDK and QEMU NVMe experiments are probed and skipped when the host cannot run them. Comparative SPDK numbers are not fabricated.
- Paths under `/dev/` and any path containing `nvme` are rejected. The laboratory never opens `/dev/nvme*`.

## Consequences

- Default `lab_runtime --serve` is a supervised multi-process pipeline.
- A recorded run can be queried after the storage process restarts.
- Default CTest stays unprivileged. SPDK and QEMU NVMe tests skip with return code 77 on this host.
