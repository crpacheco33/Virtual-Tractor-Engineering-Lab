# Module specifications

These documents describe responsibilities, public interfaces, architectural boundaries, and future integration points. P0 specifies behavior. It does not implement the modules.

| Document | Scope |
| --- | --- |
| [boundaries-and-integration-points.md](boundaries-and-integration-points.md) | Plane boundaries and later integration |
| [time-model.md](time-model.md) | Clocks, tick order, and provenance |
| [m01-tractor-simulation-engine.md](m01-tractor-simulation-engine.md) | Plant model |
| [m02-virtual-hardware-hal.md](m02-virtual-hardware-hal.md) | HAL contexts and peripherals |
| [m03-engine-ecu.md](m03-engine-ecu.md) | Engine ECU state machine and tasks |
| [m04-virtual-can.md](m04-virtual-can.md) | In-process virtual CAN |
| [later-modules.md](later-modules.md) | M05–M11 responsibilities and P2 status |
| [telemetry-record.md](telemetry-record.md) | Normalized telemetry record |
| [p2-telemetry-slice.md](p2-telemetry-slice.md) | Ingest, processing, storage, SCC, and API |
| [p3-firefox-mvp.md](p3-firefox-mvp.md) | Firefox laboratory views, polling, and honesty rules |
| [p4-embedded-expansion.md](p4-embedded-expansion.md) | Additional ECUs, FreeRTOS host target, and QEMU skip |
| [p5-automotive-protocols.md](p5-automotive-protocols.md) | Educational J1939, UDS, ISOBUS, and SocketCAN adapter |
| [p6-realtime-systems.md](p6-realtime-systems.md) | Configurable scheduler model, inversion simulation, native measurements, and clock domains |
| [p7-storage-distribution.md](p7-storage-distribution.md) | Supervised ingest, processing, and storage processes, heartbeats, and storage experiments |

P1 implements M01–M04. P2 implements M05–M08 and a localhost REST subset of M11. P3 implements the Firefox laboratory UI. P4 adds additional ECUs and the verified FreeRTOS POSIX host target. P5 adds the educational protocol subset and optional SocketCAN adapter. P6 adds the real-time execution lab. P7 splits the telemetry pipeline into supervised localhost processes and keeps SQLite as the default backend.
