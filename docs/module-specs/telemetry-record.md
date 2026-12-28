# Normalized telemetry record

P1 defines the record shape for later processing. The P1 decoder test maps a golden CAN frame onto this shape. The Processing Node is not implemented in P1.

## Fields

| Field | Rule |
| --- | --- |
| `schema_version` | Integer, currently `1` |
| `run_id` | String |
| `source_id` | String, P1 default `engine-ecu-01` |
| `sequence` | Decimal string at JSON boundaries |
| `simulation_time_ns` | Decimal string at JSON boundaries |
| `signal` | Stable signal name |
| `value` | Number in the documented unit |
| `unit` | Unit string |
| `quality` | `good`, `degraded`, or `invalid` |
| `provenance` | `simulated`, `emulated`, or `native_observed` |

P1 signal names:

- `engine.coolant_temperature` in `degC`
- `engine.rpm` in `rpm`
- `engine.state` as a numeric state identifier
- `engine.fault_code` as a numeric fault code

JavaScript consumers must not parse 64-bit counters as JSON numbers.

## Quality

- `good`: frame validated and values inside documented ranges
- `degraded`: usable with a documented limitation
- `invalid`: validation failed or range check failed

See `common/contracts/schemas/telemetry_record.schema.json` and the golden fixtures.
