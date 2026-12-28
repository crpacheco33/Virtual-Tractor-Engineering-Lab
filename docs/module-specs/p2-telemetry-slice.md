# P2 telemetry slice

## Path

Educational CAN frame `0x100` -> ingest validation -> processing decode -> SQLite storage -> query API.

The ECU control loop does not wait on ingest, storage, or the live stream.

## Ingest

- Accepts only valid educational Engine ECU frames.
- Records run ID, source ID, simulation time, host monotonic receive time, and ingest sequence.
- Queue capacity is 1024. Overflow drops the newest record and counts the drop.

## Processing

- Decodes `0x100` into `engine.rpm`, `engine.coolant_temperature`, `engine.state`, and `engine.fault_code`.
- Preserves sequence and simulation time as decimal strings.
- Detects sequence gaps, including wrap from 65535 to 0 as the expected next value.
- Live queue capacity is 64. A disconnected live consumer does not stop storage.

## Storage

- SQLite backend behind `append_batch`, `query_range`, `flush`, and `health`.
- Query by run ID and simulation-time range.
- Writer queue capacity is 1024.
- Unavailable storage marks the SCC node `DEGRADED` and does not stop ECU control.

## SCC

- Commands: start, pause, resume, step, stop, reset.
- Each command carries a request ID and returns an acknowledgment.
- Losing the SCC is not treated as permission to change actuator outputs. P2 simply stops issuing new run commands.

## API

Localhost REST only:

- `POST /runs/start|pause|resume|step|stop|reset`
- `POST /engine/start`, `/engine/throttle`, `/engine/load`
- `POST /faults/cooling-loss`
- `GET /health`
- `GET /runs/{run_id}/telemetry?from=&to=`

P3 serves the Firefox UI from the same localhost origin and polls `/snapshot`. WebSocket live streaming remains a later transport improvement.
