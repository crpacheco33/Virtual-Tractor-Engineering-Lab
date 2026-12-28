# ADR-0013: P2 transport and process model

- Status: Accepted
- Date: 2026-12-28

## Context

P2 must move educational CAN frames through ingest, processing, and storage, and expose run control through a local API. The architecture prefers a small number of processes and a simple local transport.

## Decision

- P2 keeps one native runtime process, `lab_runtime`. Module interfaces remain separate.
- Inside that process, modules exchange typed records.
- Cross-boundary messages use bounded newline-delimited JSON, schema version 1.
- A later process split may reuse the same NDJSON records over loopback TCP.
- Boost.Asio is deferred. The P2 baseline uses typed in-process calls and a localhost HTTP API implemented with POSIX sockets.
- The API binds to `127.0.0.1` only.

## Consequences

- P2 can prove the telemetry path without a broker or a custom binary protocol.
- Three-process deployment remains an expansion step after the contracts stay stable.
