# ADR-0001: Backend language and build

- Status: Accepted
- Date: 2026-12-28

## Context

The laboratory backend must be understandable, locally buildable, and suitable for later embedded and systems work. The default developer machine is Ubuntu Linux x86-64.

## Decision

- Backend implementation language is C++17.
- Firmware-facing HAL headers are C-compatible so a later C firmware target can call them.
- Build system is CMake 3.21 or newer with Ninja.
- Tests run through CTest.
- The `dev` preset uses Debug, warnings as errors, and AddressSanitizer plus UndefinedBehaviorSanitizer on GCC and Clang.
- Default configure, build, and test commands require no administrative privileges.

## Consequences

- P0 ships a smoke test only. Domain libraries appear in P1.
- Frontend tooling is deferred until P3 and is not part of this ADR.
- Later optional presets may add RT, SocketCAN, or device backends. They must not become the default.
