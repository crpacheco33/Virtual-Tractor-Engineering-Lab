# ADR-0009: Backpressure and fault isolation

- Status: Accepted
- Date: 2026-12-28

## Context

Telemetry overload, a disconnected analyzer, or a later storage failure must not stop ECU control. Unbounded queues would hide that failure as memory growth.

## Decision

- Every cross-module queue is bounded and has an overflow policy.
- P1 in-process CAN subscriber queue capacity is 32 frames.
- Overflow policy for that telemetry queue is drop-newest, with a saturating drop counter.
- A disconnected subscriber is treated as an absent consumer. Publication still returns without blocking the ECU.
- ECU control and sensor tasks never wait on telemetry consumers.
- Later ingest capacity is 1024 records with the same drop-newest telemetry policy unless a later ADR replaces it.
- Command queues reject new commands when full. They do not block the control loop.

## Consequences

- P1 tests must cover a disconnected subscriber and a saturated queue.
- Drop counts are observable. Silent loss is not acceptable.
