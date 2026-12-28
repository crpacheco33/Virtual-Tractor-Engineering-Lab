# M04 — Virtual Automotive Network

## Responsibility

Carry educational CAN frames between the Engine ECU and in-process consumers.

## Boundary

P1 is an in-process virtual bus. It does not use SocketCAN, root, or manufacturer databases. It does not claim physical arbitration or electrical error behavior.

## Public interface

- `send(frame)`
- `subscribe(filter)`
- `receive()`
- `configure_fault(drop or delay)` for later tests

## Queue policy

Each subscriber has a bounded queue of 32 frames. If the queue is full, the newest frame is dropped and the subscriber drop counter increments. `send` does not block the ECU.

A disconnected or unsubscribed consumer is not an error for the publisher.

## Frame rules

The P1 Engine ECU publishes educational ID `0x100` as specified in `common/contracts/README.md`. P4 adds educational IDs `0x200`, `0x300`, and `0x400`. Those frames are not J1939.

Malformed frames are rejected by validation before delivery. Injected drops, when enabled, increment a bus drop counter and do not rewrite payload bytes.

## Future integration

- P2 ingest consumes the same raw frame contract.
- P5 may add a SocketCAN/`vcan` adapter behind the same interface after a capability check.
- J1939 encoding is a later codec, not a change to `0x100`.

## Acceptance for P1

- Two endpoints exchange a known `0x100` fixture.
- Validation rejects a bad DLC.
- A full subscriber queue drops frames and counts them.
- ECU control continues when no subscriber is attached.
