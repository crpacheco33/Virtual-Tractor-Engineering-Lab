# ADR-0016: P4 FreeRTOS host target and additional ECUs

- Status: Accepted
- Date: 2026-12-28

## Context

P4 requires a verified firmware execution target, additional ECUs, and observable task behavior. The architecture forbids committing to QEMU or a board before a spike. This host has no `qemu-system-arm`, `qemu-system-aarch64`, or `arm-none-eabi-gcc`. FreeRTOS-Kernel V11.3.3 with the GCC POSIX port does compile and run on this Linux x86-64 host.

ADR-0004 requires the simulation clock and tick order to remain the laboratory time source. FreeRTOS must not silently replace that order.

## Decision

- The verified P4 firmware target is FreeRTOS-Kernel V11.3.3 on the GCC POSIX/Linux host port. It is labeled `freertos-posix-host`. It is not a Cortex-M emulator and it is not a hard real-time result.
- QEMU Cortex-M remains skipped until those tools exist and a board image is verified. The default suite reports that skip.
- Engine ECU application logic stays portable. Sensor, control, CAN, and diagnostics work runs in FreeRTOS tasks with documented priorities.
- The laboratory orchestrator still owns simulation time. On each due period it releases the corresponding FreeRTOS task and waits for completion, in the ADR-0004 order. FreeRTOS ticks continue for the POSIX port, but they do not advance simulation time.
- Transmission, Hydraulic, and VCU nodes are additional educational ECUs. They keep the cooperative simulation task model in P4 and use independent HAL contexts.
- Educational frames `0x200`, `0x300`, and `0x400` are original contracts. They are not J1939.
- The default `dev` profile disables sanitizers. The POSIX port's `SIGALRM` tick and pthread-key allocation are incompatible with the current ASan interceptors on this host. An optional `sanitize` preset remains available and is not the FreeRTOS verification profile.

## Consequences

- Firmware task run counts and FreeRTOS blocked/running observations can be shown from the backend.
- Replay still uses the simulation clock. Host load can affect how long a lockstep wait takes, not the recorded simulation timestamps.
- A later QEMU or board target must implement the same HAL contexts and must be documented against ADR-0004 rather than replacing it.
