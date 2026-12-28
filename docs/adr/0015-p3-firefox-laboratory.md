# ADR-0015: P3 Firefox laboratory

- Status: Accepted
- Date: 2026-12-28

## Context

P3 is the interactive laboratory MVP. The recommended dashboard layout shows a tractor cutaway, ECU inspector, task timeline, sensor plots, architecture flow, and system trends. The current backend is a cooperative Engine ECU simulation, educational CAN frame `0x100`, and SQLite storage.

## Decision

- The Firefox UI is a React + TypeScript + Vite application served from the same localhost origin as the API.
- `lab_runtime --serve` hosts `web-interface/dist` and the REST API on `127.0.0.1`.
- Live values come from `GET /snapshot` and recorded values come from `GET /runs/{run_id}/telemetry`.
- The dashboard follows the recommended laboratory layout. Labels stay honest: cooperative tasks, educational CAN `0x100`, and SQLite.
- Later technologies such as FreeRTOS, J1939, SPDK, and hard real-time measurements are not presented as live P3 results.
- P3 live updates use bounded polling. WebSocket streaming remains a later transport improvement.
- The tractor cutaway is an original educational illustration. Other labeled ECUs have no live values in P3.

## Consequences

- A developer can operate a local tractor run, inspect the Engine ECU, observe backend telemetry, inject a virtual fault, and query recorded data without fabricated mock metrics.
- Disconnected or failed API calls mark displayed values as stale.
