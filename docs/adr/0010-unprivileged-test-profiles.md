# ADR-0010: Unprivileged test profiles

- Status: Accepted
- Date: 2026-12-28

## Context

The laboratory must be usable on a normal Ubuntu account. Real-time scheduling, `vcan`, hugepages, VFIO, and SPDK devices need extra capabilities and must not be required for the default suite.

## Decision

- The default profile is `dev`. It needs no administrative privileges, physical devices, or cloud accounts.
- Optional later profiles cover emulation, Linux RT, SocketCAN, and isolated storage devices.
- If an optional capability is missing, the corresponding test reports skipped or unsupported. It must not fabricate a native result.
- Default tests never bind host disks, enable unrestricted `SCHED_FIFO`, or require root.

## Consequences

- CI and local P0/P1 verification use only `cmake --preset dev`, `cmake --build --preset dev`, and `ctest --preset dev`.
- Privilege-requiring experiments remain opt-in documentation and later jobs.
