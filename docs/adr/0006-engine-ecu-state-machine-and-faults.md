# ADR-0006: Engine ECU state machine and faults

- Status: Accepted
- Date: 2026-12-28

## Context

Fault injection must exercise the plant and the ECU observation path. Directly forcing the ECU into `FAULT` would hide whether the sensor, HAL, and thresholds work. Critical faults that clear themselves when temperature drops would hide latching behavior.

## Decision

- States are `INITIALIZING`, `STANDBY`, `RUNNING`, `WARNING`, `FAULT`, and `SHUTDOWN`.
- Legal transitions, events, guards, and actions are listed in `docs/module-specs/m03-engine-ecu.md`.
- Educational thresholds: warning at or above 105.00 degC, critical/fault at or above 115.00 degC, recovery temperature at or below 100.00 degC.
- `FAULT` is latched. Temperature falling below 100.00 degC is necessary but not sufficient to leave `FAULT`.
- Leaving `FAULT` requires the documented recovery guard, including an explicit clear or reset command.
- `CoolingLoss` is a plant fault. It reduces heat rejection. The ECU changes state only after reading temperature through the HAL.

## Consequences

- P1 acceptance injects cooling loss and waits for the ECU to enter `FAULT` from ADC samples.
- Tests that write the state enum directly are not acceptable evidence of fault handling.
- Warning may clear when temperature recovers. Critical fault may not.
