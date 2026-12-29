# Later modules (M05–M11)

These modules were specified in P0. P2 implements M05–M08 and a localhost REST subset of M11. P3 implements the Firefox laboratory UI with REST polling. P4 adds additional ECUs and a FreeRTOS POSIX host target. P5 adds educational J1939, UDS, ISOBUS, and an optional SocketCAN adapter. P6 implements M09. P7 runs M05–M07 as supervised localhost processes and keeps SQLite as the default M07 backend. M10, WebSocket live streams, QEMU Cortex-M, and SPDK remain later or skipped when the host cannot run them.

## M05 — Ingest Node

Receives raw frames, validates them, timestamps reception, and emits a bounded raw-record stream. Decoding and persistence stay downstream. Overload drops records and counts them. DPDK is not an MVP dependency.

## M06 — Processing and Enrichment Node

Decodes versioned message definitions, adds identity and units, and publishes normalized records to storage and a bounded live stream. A disconnected UI must not stop storage.

## M07 — Storage Node

Persists telemetry behind `append_batch`, `query_range`, `flush`, and `health`. SQLite is the first backend. SPDK is a later isolated experiment and must never target the developer system disk.

## M08 — System Control Center

Owns runs, scenarios, node inventory, and start/pause/step/stop/reset. Node states are `CREATED`, `STARTING`, `READY`, `RUNNING`, `DEGRADED`, `STOPPING`, `STOPPED`, and `FAILED`. Losing the SCC is not permission to drive an uncontrolled virtual actuator.

## M09 — Real-Time Execution Lab

Separates a deterministic scheduler model from native Linux measurements. Missing privileges or `PREEMPT_RT` are reported as skipped. Measured maximum latency is not a proven WCET.

## M10 — Observability Platform

Structured logs, documented metrics, and later Prometheus, Grafana, and OpenTelemetry. Instrumentation stays bounded.

## M11 — API Gateway and Web Interface

Firefox talks to a localhost API. REST carries commands. WebSocket carries bounded live data. Displayed values come from backend records. Disconnected nodes and stale values are shown as such.

## Integration rule

Later modules consume the P0 contracts. They do not invent a second Engine ECU frame, a second clock domain, or a blocking path into the control loop.
