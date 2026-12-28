# Engineering and publication review for 0.2.0

Repository: jojo-shenanigans/yen
Visibility: PRIVATE
Public publication authorized: NO
Public publication performed: NO

[Canonical repository](https://github.com/jojo-shenanigans/yen). The repository was created private with main as the default branch. No public distribution is authorized.

## Delivery assessment

- Implemented and exercised locally: source-independent C17 engine, typed dump reads and copy edits, conditional restoration, AoB, refinement, bounded CLI pages, sessions, versioned JSON, deterministic fixtures, skill workflows and Windows x64 binaries. See [build and installation](../README.md), [architecture and capabilities](architecture.md), [compatibility matrix](compatibility.md) and [performance](performance.md).
- CrossOver live tests against the sandbox read 100 at 0x104, scanned 128 aligned words, refined the session, located DE at 0x130, saved a 512-byte snapshot, detected termination and rejected reuse on restart. The named game test found two values of 100 without an address, rejected ambiguous edits, isolated 75 after damage, changed it to 90 and restored 75. Independent reads verified both results. Direct address writes and native Unix process access remain unsupported.
- Validation includes CLI schema checks, the workflow in the skill, CTest, AddressSanitizer, UndefinedBehaviorSanitizer, Clang static analysis and 50,000 parser fuzz iterations. Linux LeakSanitizer and the earlier native Windows runtime tests passed. See the [validation runs](https://github.com/jojo-shenanigans/yen/actions/workflows/ci.yml) for Wine results. Agent application discovery was not exercised. Linux CI packages the tested MinGW build on private main pushes or manual dispatch, with seven-day artifact retention.
- src contains the core, CLI and storage modules. tests contains fixtures, integration, packaging and fuzz tools. benchmarks contains the measurement script. schemas, skills, docs and .github/workflows hold the interface, operator instructions, evidence and automation respectively. The Windows build uses MinGW-w64 on Linux.
- Security review covered bounds, corrupt state, process access, outputs, workflow permissions and disclosure. No production third-party framework or proprietary fixture is required. Review [remaining trust assumptions](../SECURITY.md). No known critical defect was found in the tested paths. This is not an independent audit.

## Publication gate

Hold for explicit owner approval, final CI review, license and toolchain redistribution review, and a fresh history and artifact inspection for secrets and private data. MIT attribution is to jojo-shenanigans contributors. Private packages contain the executable, README and license or the standalone skill, plus separate SHA-256 checksums. Packaging does not publish releases. Remaining engineering questions include sparse candidate storage for larger workloads, more extensive CLI and session fuzzing and whether additional translated environments justify support. Keep the current limits until measured.
