# Validation scope

[Validation runs](https://github.com/jojo-shenanigans/yen/actions/workflows/ci.yml)
record the revision and result for each check. See the [platform matrix](compatibility.md)
and [benchmark method](performance.md) for limits on those results.

| Check | What it exercises |
| --- | --- |
| Linux CTest | Numeric conversions, file operations, sessions and skill examples |
| Clang | Static analysis, address and undefined behavior sanitizers, leak detection |
| libFuzzer | 50,000 inputs per target for values and patterns, then CLI arguments and session files |
| MinGW-w64 and Wine | Windows x64 CLI, synthetic process identity, refinement, writes and restoration |
| Distribution | Offline links, checksums, packaged version and a second build with the same toolchain |

The controlled process changes a counter and releases an allocation. The test
checks that stale candidates disappear, an old expectation fails and a later
refinement becomes the new restore point. A restarted process invalidates the session.

These checks cannot establish that a unique candidate represents the intended field.
Review the [operating assumptions](../SECURITY.md) before editing.
Agent discovery and native Windows behavior require independent verification.
