# P7 storage and distribution

P7 splits the telemetry pipeline into supervised child processes and documents storage behavior on this host.

## Runtime

`lab_runtime --serve` starts:

- `vtel_ingest_node`
- `vtel_processing_node`
- `vtel_storage_node`

The supervisor assigns localhost ports and passes them on the child command line. `--self-test` stays in-process so the P2 fixture remains deterministic.

## Transport

Messages are schema version 1 NDJSON on `127.0.0.1`. The maximum line size is 8192 bytes. Each connection keeps a bounded send queue of 1024 lines and drops the newest line when the queue is full.

## Failure handling

Each child sends a heartbeat about every 200 ms. A heartbeat older than 1 s is `DEGRADED`. A heartbeat older than 3 s is `FAILED`. A crashed child is restarted a bounded number of times. Tractor control continues if a pipeline child dies. Losing `lab_runtime` stops new run commands. Children have no actuator path.

## Storage

SQLite remains the default backend. The storage process owns the database file. Device paths and system NVMe paths are rejected.

SPDK and QEMU NVMe are optional experiments. On a host without SPDK, QEMU, or hugepages, those experiments are skipped. The SQLite benchmark writes and queries a temporary file and does not invent SPDK results.

A verified temporary-file run on this host used 2000 telemetry records, queried 2000 records, and completed in 146846133 ns with SQLite DELETE journaling and an explicit flush. SPDK comparative numbers are omitted because the SPDK experiment was skipped.

## UI

Storage Inspector and System Topology show backend node health, heartbeat age, skip reasons, and SQLite benchmark fields. They do not show fabricated SPDK metrics.
