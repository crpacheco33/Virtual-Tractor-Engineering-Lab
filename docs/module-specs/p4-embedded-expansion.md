# P4 — Embedded expansion

## Scope

P4 adds Transmission, Hydraulic, and VCU nodes, plus a verified FreeRTOS Engine ECU host target. Steering and Implement remain later work. SocketCAN and J1939 remain P5.

## Verified target spike

| Capability | Result on this host |
| --- | --- |
| Linux x86-64 GCC | Available |
| FreeRTOS-Kernel V11.3.3 GCC POSIX port | Verified |
| `qemu-system-arm` / `qemu-system-aarch64` | Missing, skipped |
| `arm-none-eabi-gcc` | Missing, skipped |

The FreeRTOS target is a host simulator. Task observations are POSIX-port observations. They are not Cortex-M cycle counts and they are not WCET evidence.

## Relationship to the tractor model

1. The plant steps on the 10 ms simulation clock.
2. Each ECU HAL context samples only the plant quantities assigned to that ECU.
3. Engine ECU work runs in FreeRTOS tasks released by the laboratory tick.
4. Transmission writes a gear through GPIO. Hydraulic writes a valve PWM. The plant applies those actuators after the ECU tasks of that tick.
5. Educational CAN frames carry ECU state to ingest. Persistence failure still does not block ECU control.

## Additional ECU models

| ECU | Sensors | Actuator | Frame |
| --- | --- | --- | --- |
| Transmission | RPM ADC, speed ADC | Gear GPIO bits 0..2 | `0x200` |
| Hydraulic | Pressure ADC, engine-running GPIO | Valve PWM | `0x300` |
| VCU | RPM ADC, engine-running GPIO, received `0x100`/`0x200` | none | `0x400` |

Plant speed is `rpm * gear_ratio` while the engine is running. Gear ratios are educational: 0.004, 0.007, 0.010, 0.013. Hydraulic pressure is pump pressure scaled by valve permille. Pump pressure remains `20 + rpm/100` bar while running.

## Engine FreeRTOS tasks

| Task | Priority | Period | Work |
| --- | --- | --- | --- |
| Lab Orchestrator | 5 | laboratory step | Release due Engine tasks in ADR-0004 order |
| Engine Control | 4 | 10 ms | State machine and PWM |
| Sensor Read | 3 | 20 ms | ADC acquisition |
| CAN Tx | 2 | 100 ms | Publish `0x100` |
| Diagnostics | 1 | 1000 ms | Diagnostic counters |

Between laboratory steps the Engine tasks wait on FreeRTOS semaphores and are observed as `Blocked`.

## Acceptance

- Same seed and Engine inputs still move RPM, latch FAULT on cooling loss, and keep control running when CAN consumers stall.
- After engine start, Transmission selects a gear, Hydraulic opens the valve, and pressure rises.
- Snapshot task records include FreeRTOS run counts and cooperative run counts for the additional ECUs.
- Missing QEMU tools produce a skipped test, not a fabricated emulator result.
