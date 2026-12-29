# ADR-0017: P5 educational automotive protocol subset

- Status: Accepted
- Date: 2026-12-29

## Context

P5 requires a SocketCAN/`vcan` adapter, a documented J1939 subset, and selected UDS/ISOBUS learning scenarios. ADR-0007 keeps educational frames `0x100`–`0x400` and forbids renaming them into PGNs. The default profile remains unprivileged. This host has Linux CAN headers, but `vcan0` is absent and the default suite must not require root or a physical CAN interface.

The laboratory also must not copy manufacturer databases or claim a certified J1939, UDS, or ISO 11783 stack.

## Decision

- Educational standard frames `0x100`, `0x200`, `0x300`, and `0x400` stay in force.
- The J1939 subset uses 29-bit identifiers with the public priority / data page / PDU format / PDU specific / source address layout. Status PGNs `0xFF10`, `0xFF20`, `0xFF30`, and `0xFF40` and source addresses `0x80`–`0x83` are original laboratory assignments. Payloads reuse the educational engineering units. This is not SAE J1939 compliance.
- UDS learning uses ISO-TP single frames on educational diagnostic identifiers `0x7E0` and `0x7E8`. Supported services are session control, ReadDataByIdentifier, ReadDTCInformation, and ClearDiagnosticInformation. A latched overtemperature FAULT is reported as educational DTC `0x010201`. Clear is rejected with NRC `0x22` while the documented recovery condition is false.
- The ISOBUS learning scenario publishes an address claim with an educational NAME and a proprietary implement-status PGN `0xFF50`. It is not an ISOBUS certified implement.
- SocketCAN is an optional adapter. Only interface names beginning with `vcan` may be opened. Missing `vcan0` is reported as skipped. The control loop stays on the in-process virtual bus.
- Protocol frames are accepted by the virtual bus and ingest only after codec validation. Processing decodes them into telemetry records.

## Consequences

- P1–P4 educational decode tests remain valid.
- The UI can show decoded protocol frames and diagnostic results from backend snapshots.
- A later certified or multi-frame protocol stack must add new contracts rather than relabeling the educational subset.
