# P3 Firefox MVP

## Scope

P3 adds the local laboratory UI on top of the P2 telemetry slice. The browser talks only to the localhost API gateway. Displayed numbers originate from backend snapshots or SQLite query results.

## Runtime

```bash
cmake --preset dev
cmake --build --preset dev
cd web-interface && npm install && npm run build
./build/dev/lab_runtime --serve --port 8080 --db /tmp/vtel-run.sqlite --ui web-interface/dist
```

Open `http://127.0.0.1:8080` in Firefox.

While a run is `running`, the runtime advances the deterministic 10 ms simulation from a background stepper. Pause stops that advance. The UI polls `/snapshot`.

## Views

| View | Backend source |
| --- | --- |
| Tractor | Plant snapshot, run state, storage health, live history of RPM and temperature |
| ECU Inspector | Engine ECU state, fault, latch, cooperative tasks |
| Task Timeline | Documented cooperative periods and observed control steps |
| CAN Analyzer | Recent educational `0x100` frames decoded by the backend |
| Storage | SQLite health and historic telemetry query |
| System Topology | SCC run/node state and ingest counters |
| Fault Injection | Cooling-loss plant fault, ECU latch, explicit clear and reset |

## Honesty rules

- Provenance is `simulated`.
- P3 labeled FreeRTOS as later work. P4 replaces that Engine ECU label with the verified POSIX host target.
- J1939, SPDK, and measured latency or deadline misses remain later milestones.
- Other tractor ECUs may appear on the cutaway as labels only in P3; P4 exposes live Transmission, Hydraulic, and VCU snapshots.
- If the API is offline, the UI reports stale values instead of inventing live measurements.

## Acceptance

Firefox can start a run, change throttle or load, inspect the Engine ECU, observe backend RPM and temperature, inject cooling loss, observe a latched ECU fault, and query recorded telemetry.
