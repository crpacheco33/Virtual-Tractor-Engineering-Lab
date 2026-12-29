# Architectural boundaries and integration points

## Planes

| Plane | Responsibility | Current status |
| --- | --- | --- |
| Simulation | Plant physics and virtual sensors | Implemented in P1 |
| Embedded | ECU control logic | Engine ECU in P1; Transmission, Hydraulic, VCU, and FreeRTOS POSIX host target in P4 |
| Data | CAN, ingest, processing, storage | Educational CAN in P1; ingest, processing, and SQLite in P2; J1939/UDS/ISOBUS decode in P5 |
| Control | Runs, node lifecycle, fault coordination | SCC and localhost commands in P2 |
| Observability | Logs, metrics, traces | P3 shows backend counters; Prometheus remains later |
| Presentation | API and Firefox UI | P3 laboratory UI; the browser never talks to firmware directly |

## Hard boundaries

- The plant-to-ECU-to-plant loop does not depend on telemetry persistence or the UI.
- ECU control tasks do not block on CAN subscribers, ingest, storage, or presentation.
- The SCC manages experiments. It is not the ECU scheduler.
- The browser communicates with the API gateway only.
- Educational models are labeled as simulated. Native or emulated observations stay distinct through provenance.

## Future integration points

| From | To | Contract |
| --- | --- | --- |
| Plant | HAL sensor models | Snapshot fields and ADC conversion |
| HAL | ECU | C-compatible context API |
| ECU | Plant | Latched actuator outputs |
| ECU | Virtual CAN | Educational frame `0x100` |
| Virtual CAN | Ingest | Raw frame records |
| Processing | Storage and live stream | Normalized telemetry records |
| SCC | All nodes | Command, acknowledgment, and status schemas |
| API | UI | REST commands and bounded WebSocket streams |

P2 and P3 keep one local runtime process. In-process typed interfaces are used, and the contracts above still apply. The Firefox UI uses REST polling in P3.
