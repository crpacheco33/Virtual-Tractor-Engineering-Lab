# ADR-0003: P1 process model

- Status: Accepted
- Date: 2026-12-28

## Context

The architecture allows incremental distribution. The first vertical slice must prove plant, HAL, Engine ECU, and CAN behavior without a premature service mesh.

## Decision

- P1 is one in-process executable plus unit tests.
- Module interfaces remain transport-neutral even while they are linked into that executable.
- Loopback JSON framing, ingest, SQLite, SCC, and the HTTP/WebSocket API wait until P2.
- No Kafka, DPDK, custom binary protocol, or message broker is introduced to make the system look distributed.

## Consequences

- P1 tests can exercise disconnected in-process consumers without sockets.
- P2 may split processes only after the P1 interfaces and contracts are stable.
