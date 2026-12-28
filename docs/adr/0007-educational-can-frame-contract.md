# ADR-0007: Educational CAN frame contract

- Status: Accepted
- Date: 2026-12-28

## Context

P1 needs a stable frame so the Engine ECU can publish state without waiting for J1939. Presenting that frame as J1939 or as a manufacturer message would be false.

## Decision

- P1 uses educational standard 11-bit identifier `0x100`.
- The frame is not manufacturer-specific and is not J1939-compliant.
- Payload layout, state identifiers, fault codes, little-endian encoding, ranges, validation, and sequence rollover are defined in `common/contracts/README.md`.
- J1939, UDS, and ISOBUS codecs are later milestones with their own identifiers and fixtures.

## Consequences

- Decoders for `0x100` must reject frames that fail validation.
- Later protocol work adds new contracts. It does not rename `0x100` into a PGN.
