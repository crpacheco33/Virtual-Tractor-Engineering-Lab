# P5 — Automotive protocols

## Scope

P5 adds a documented educational J1939 subset, selected UDS and ISOBUS learning scenarios, and an optional SocketCAN/`vcan` adapter. Educational frames `0x100`–`0x400` remain unchanged.

## Host capability

| Capability | Result on this host |
| --- | --- |
| Linux CAN headers | Present |
| `vcan0` | Absent |
| Default suite | Unprivileged; SocketCAN test skipped |

The in-process virtual bus remains the laboratory transport. SocketCAN is opened only for a `vcan*` interface after a capability check. The adapter never binds `can0` or another physical interface.

## J1939 subset

Identifier layout: priority, reserved bit 0, data page, PDU format, PDU specific, source address.

| PGN | Source | Payload |
| --- | --- | --- |
| `0xFF10` | `0x80` Engine ECU | Same engineering fields as `0x100` |
| `0xFF20` | `0x81` Transmission | Same engineering fields as `0x200` |
| `0xFF30` | `0x82` Hydraulic | Same engineering fields as `0x300` |
| `0xFF40` | `0x83` VCU | Same engineering fields as `0x400` |

These PGNs are laboratory assignments. They are not manufacturer PGNs and they are not a certified J1939 stack.

## UDS learning scenario

- Request `0x7E0`, response `0x7E8`, ISO-TP single frame, DLC 8
- Services: `0x10`, `0x22`, `0x19`, `0x14`
- DIDs: `0xF100` rpm, `0xF101` coolant temperature, `0xF102` state, `0xF103` fault
- Latched overtemperature FAULT maps to DTC `0x010201`
- Clear is refused with NRC `0x22` until the Engine ECU recovery condition is true

FAULT remains latched until the documented clear or reset. Cooling restore alone does not clear it.

## ISOBUS learning scenario

- Address claim PGN `0xEE00` with educational NAME manufacturer code `0x7FE`
- Implement status PGN `0xFF50` from source address `0x84`
- The learning node is not a certified ISO 11783 implement

## Acceptance

- Golden fixtures decode educational J1939, UDS, and ISOBUS frames.
- Malformed protocol frames are rejected.
- A cooling-loss FAULT is readable as a UDS DTC, and a hot clear request is rejected.
- Pipeline storage contains decoded J1939 and ISOBUS signals.
- Missing `vcan0` skips the SocketCAN test instead of fabricating a native result.
