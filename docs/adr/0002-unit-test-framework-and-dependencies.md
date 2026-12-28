# ADR-0002: Unit test framework and dependencies

- Status: Accepted
- Date: 2026-12-28

## Context

P1 needs a small C++ unit test framework. The build must remain offline after checkout, and third-party licenses must be preserved.

## Decision

- P0 uses a dependency-free CTest smoke executable. No test framework is vendored yet.
- P1 unit tests will use doctest 2.5.3, vendored as a single header under `third_party/doctest/` together with the upstream MIT license file.
- The project will not use FetchContent or any configure-time download.
- Every later third-party component must be pinned to an exact version and keep its license text in tree.
- Boost, SQLite, Asio, React, and other later-stack libraries are out of P0 and out of the first P1 slice until their milestone.

## Consequences

- Adding doctest is a P1 prerequisite, not a P0 deliverable.
- A missing vendor tree is a build failure for tests that need it. The build must not fall back to downloading the library.
