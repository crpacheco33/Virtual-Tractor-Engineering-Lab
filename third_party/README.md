# Third-party dependencies

Configure, build, and test do not require network access.

## Vendored test framework

| Item | Pin |
| --- | --- |
| Name | doctest |
| Version | 2.5.3 |
| License | MIT |
| Location | `third_party/doctest/doctest.h` and `third_party/doctest/LICENSE.txt` |
| Fetch policy | Vendored in tree. No FetchContent and no network during build. |

The upstream license text is preserved in this directory and must not be modified.

## Vendored storage engine

| Item | Pin |
| --- | --- |
| Name | SQLite amalgamation |
| Version | 3.55.0 |
| License | Public domain |
| Location | `third_party/sqlite/` |
| Fetch policy | Vendored in tree. No download during build. |
