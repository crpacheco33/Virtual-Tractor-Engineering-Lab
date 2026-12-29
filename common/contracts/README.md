# Communication contracts

Schema version: 1

These contracts are educational. Frame `0x100` is not manufacturer-specific and is not J1939-compliant. P5 adds a separate educational J1939, UDS, and ISOBUS subset documented in `docs/module-specs/p5-automotive-protocols.md`.

JSON schemas live in `schemas/`. Golden fixtures live in `fixtures/`. P0 stores the contracts only. Runtime codecs appear in P1 and must match these fixtures.

## Raw CAN frame record

| Field | Rule |
| --- | --- |
| `bus_id` | String, P1 default `vcan-edu-0` |
| `frame_id` | Integer CAN identifier |
| `frame_format` | `standard` for 11-bit IDs; `extended` for 29-bit educational J1939/ISOBUS IDs |
| `dlc` | Payload length in bytes |
| `payload_hex` | Lowercase hex, two digits per byte, no separators |
| `source_id` | Optional producer identity |

## Educational Engine ECU frame `0x100`

- Identifier: `0x100`
- Format: standard 11-bit
- DLC: exactly 8
- Byte order: little-endian for multi-byte fields

| Offset | Size | Field | Encoding |
| --- | --- | --- | --- |
| 0 | 1 | `state_id` | Unsigned |
| 1 | 1 | `fault_code` | Unsigned |
| 2 | 2 | `rpm` | `uint16` little-endian |
| 4 | 2 | `coolant_temperature` | `int16` little-endian, hundredths of a degree Celsius |
| 6 | 2 | `sequence` | `uint16` little-endian |

### State identifiers

| ID | State |
| --- | --- |
| 0 | `INITIALIZING` |
| 1 | `STANDBY` |
| 2 | `RUNNING` |
| 3 | `WARNING` |
| 4 | `FAULT` |
| 5 | `SHUTDOWN` |
| 6–254 | Reserved, invalid in schema version 1 |
| 255 | Invalid |

### Fault codes

| Code | Meaning |
| --- | --- |
| 0 | `NONE` |
| 1 | `OVERTEMP_WARNING` |
| 2 | `OVERTEMP_CRITICAL` |
| 3 | `SENSOR_INVALID` |
| 4–254 | Reserved, invalid in schema version 1 |
| 255 | Invalid |

### Numeric ranges

| Field | Valid encoded range | Valid engineering range |
| --- | --- | --- |
| `rpm` | 0–8000 | 0–8000 rpm |
| `coolant_temperature` | -4000–15000 | -40.00–150.00 degC |
| `sequence` | 0–65535 | wraps after 65535 |

Encoded values outside the valid range are decoded with `quality = invalid`.

### Sequence rollover

- After reset, the first published frame uses sequence `0`.
- Each successful publication attempt that is accepted by the bus increments the sequence, including frames later dropped by a full subscriber queue.
- After `65535`, the next sequence is `0`.
- A receiver treats `0` after `65535` as wrap, not as a gap.
- Any other unexpected jump is a gap or reorder and must be detectable.

### Validation

A frame is valid only if all of the following hold:

1. `frame_format` is `standard`.
2. `frame_id` is `0x100` for this contract.
3. `dlc` is 8 and `payload_hex` contains exactly 16 hex digits.
4. `state_id` is in `0..5`.
5. `fault_code` is in `0..3`.
6. Decoded rpm and temperature are inside the valid ranges.

Invalid frames are rejected by the decoder. They are not published as live `good` telemetry.

## Educational Transmission ECU frame `0x200`

- Identifier: `0x200`
- Format: standard 11-bit
- DLC: exactly 8
- Byte order: little-endian for multi-byte fields
- Not J1939 and not manufacturer-specific

| Offset | Size | Field | Encoding |
| --- | --- | --- | --- |
| 0 | 1 | `state_id` | Same educational state identifiers as `0x100` |
| 1 | 1 | `gear` | `0` neutral, `1..4` educational gears |
| 2 | 2 | `rpm` | `uint16` little-endian |
| 4 | 2 | `speed` | `uint16` little-endian, hundredths of km/h |
| 6 | 2 | `sequence` | `uint16` little-endian |

## Educational Hydraulic ECU frame `0x300`

| Offset | Size | Field | Encoding |
| --- | --- | --- | --- |
| 0 | 1 | `state_id` | Same educational state identifiers as `0x100` |
| 1 | 1 | `fault_code` | Same educational fault codes as `0x100` |
| 2 | 2 | `pressure` | `uint16` little-endian, hundredths of a bar |
| 4 | 2 | `valve` | `uint16` little-endian, 0 to 1000 permille |
| 6 | 2 | `sequence` | `uint16` little-endian |

## Educational VCU frame `0x400`

| Offset | Size | Field | Encoding |
| --- | --- | --- | --- |
| 0 | 1 | `state_id` | VCU operating state |
| 1 | 1 | `engine_state` | Last accepted Engine ECU state |
| 2 | 1 | `gear` | Last accepted Transmission gear |
| 3 | 1 | `flags` | Bit 0 engine running, bit 1 engine FAULT |
| 4 | 2 | `speed` | `uint16` little-endian, hundredths of km/h |
| 6 | 2 | `sequence` | `uint16` little-endian |

## P5 educational protocol subset

P5 keeps `0x100`–`0x400` and adds a separate educational subset:

- Extended J1939-style status PGNs `0xFF10`, `0xFF20`, `0xFF30`, and `0xFF40`
- UDS single frames on `0x7E0` / `0x7E8`
- ISOBUS address claim PGN `0xEE00` and implement status PGN `0xFF50`

Golden fixtures live in `fixtures/j1939_engine_status_running.json`, `fixtures/uds_read_dtc_overtemp_critical.json`, and `fixtures/isobus_implement_address_claim.json`. These contracts are not manufacturer databases and they are not certified protocol stacks.

## Normalized telemetry record

See `schemas/telemetry_record.schema.json`. `sequence` and `simulation_time_ns` are decimal strings.

## P7 NDJSON process messages

Supervised ingest, processing, and storage children exchange schema version 1 NDJSON on `127.0.0.1`. Each line is a flat JSON object with a `type` field. Supported types are `hello`, `heartbeat`, `frame`, `raw_record`, `telemetry`, `query`, `query_begin`, `query_end`, `health`, `flush`, `flush_done`, and `shutdown`. `sequence` and `simulation_time_ns` remain decimal strings.

## P2 command and acknowledgment contracts

Commands are flat JSON objects. Every command may include `request_id`.

Acknowledgments contain:

```json
{
  "request_id": "req-local",
  "accepted": true,
  "detail": "run-1"
}
```

`sequence` and `simulation_time_ns` remain decimal strings on every JSON boundary.

Task-trace schemas remain reserved for later real-time milestones.
