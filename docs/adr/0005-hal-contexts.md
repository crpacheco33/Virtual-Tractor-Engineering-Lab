# ADR-0005: C-compatible HAL and hardware contexts

- Status: Accepted
- Date: 2026-12-28

## Context

A later firmware target may be C. Multiple virtual ECUs must run without sharing hidden hardware state. Global peripheral tables would make that impossible and would couple tests together.

## Decision

- HAL APIs are C-compatible: opaque context pointer, fixed-width integers, and explicit status codes.
- Each ECU instance owns an independent `VtelHalContext`.
- Firmware and tests never use process-global ADC, GPIO, PWM, timer, interrupt, or CAN state.
- P1 implements temperature ADC, actuator PWM, CAN send/receive, and GPIO helpers that reject unsupported channels.
- Educational peripheral models are labeled as models. They are not presented as emulated device registers.

## Consequences

- Tests can construct two ECU contexts and prove they do not observe each other's writes.
- A future QEMU or board backend must implement the same context-oriented API rather than introducing globals.
