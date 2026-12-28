# ADR-0008: Deterministic RNG and replay tolerances

- Status: Accepted
- Date: 2026-12-28

## Context

`reset(seed)` must reproduce traces. Standard library distributions are not a portable contract across implementations. Continuous plant values also need a documented comparison rule.

## Decision

- P1 uses PCG32 with a 64-bit seed. The generator and draw order are documented in `docs/module-specs/m01-tractor-simulation-engine.md`.
- `std::mt19937` and host entropy are not used for simulation noise.
- Discrete fields compare exactly: state, fault code, sequence, and event order.
- Continuous fields compare with:

  `abs(a - b) <= abs_tol + rel_tol * max(abs(a), abs(b))`

- Default tolerances: `rel_tol = 1e-6`; rpm `abs_tol = 0.01`; temperature `abs_tol = 0.01 degC`; other snapshot quantities `abs_tol = 1e-3` in their documented units.

## Consequences

- Changing the generator, seed handling, or draw order is a contract change and requires a new ADR or fixture revision.
- A replay mismatch outside tolerance is a test failure, not an expected floating-point curiosity.
