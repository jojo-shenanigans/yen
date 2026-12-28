# Architecture and data semantics

src/main.c parses allowlisted options, dispatches operations, formats results and owns invocation allocations. src/storage.c acquires one bounded buffer, verifies output and persists sessions. src/core.c accepts borrowed byte spans, a typed query, optional prior candidates and a bounded visitor. It has no OS headers or JSON logic. The caller owns buffers throughout both scan passes. The first pass counts and collects one page. Only a persistent scan repeats the operation to allocate and store exact candidate values. A read during capture can observe changes. Both passes use the same captured bytes.

| Source | Read and compare | Persist | Edit |
|---|---|---|---|
| Raw dump or snapshot | Up to 1 GiB, relative offsets | Snapshot and session | Conditional new file |
| Windows runtime | One explicit range up to 16 MiB | Snapshot and identity-bound session | Unsupported |
| Owned test buffer | Core tests only | Caller-managed | Caller-managed |

Windows uses [ReadProcessMemory](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-readprocessmemory) with query and read access, [VirtualQueryEx](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualqueryex) and process creation time. Only committed private PAGE_READONLY or PAGE_READWRITE data in a single region qualifies. Concurrent target changes are possible. There is no suspend, injection, process discovery, executable patching or write handle. Only the controlled test application is used in integration tests.

## Types and patterns

See [command syntax](../skills/yen/references/commands.md). Integer widths are bits. Signed representation uses two's complement. Byte assembly and memcpy avoid alignment and aliasing assumptions. Signed order uses a biased unsigned key. Deltas cannot wrap across the range. Deltas must fit the queried type. Between is inclusive. Floats use IEEE binary32/64, C locale and absolute tolerance (default zero). Nonfinite values and invalid booleans fail direct reads and are excluded from scans. Write preconditions compare exact bytes including signed zero. Raw bytes compare lexicographically. Patterns compile once to byte and mask arrays. Each stride tests a complete span, so adjacent and overlapping matches survive. There are no internal chunk boundaries.

## Sessions and restoration

Use an existing private directory with a simple ASCII path and names of 1–48 lowercase ASCII letters, digits, underscores or hyphens. Files are yen-NAME.yen. One writer per session. A sibling .tmp is created exclusively, closed and installed by link or move for initial creation and rename or replacement for refinement. A failed update can leave a stale temporary file. Never remove it while a writer might be active. Delete individual valid sessions explicitly. Quarantine a corrupted file manually.

Version 1 targets 64-bit little-endian hosts. The header contains 17 consecutive uint64 fields in order: version, created and updated Unix seconds, source FNV-1a fingerprint, size, zero-based type index, width, start, exclusive end, stride, big-endian flag, operator index, count, PID, base, length and creation FILETIME. Indices follow capabilities order. Dump identity fields after count are zero. A bitmap follows with one bit per source byte, low bit first, followed by packed candidate bytes in ascending offset order (256 MiB cap) and a 64-bit FNV-1a checksum of preceding bytes. This format is internal. No unrelated source bytes are stored except when every offset qualifies.

Supplying a new dump to refine declares it a related generation. Equal size is required but cannot prove common layout. Runtime matching also requires PID, creation time, base and length. A raw snapshot loses that identity. A restore uses the preserved original as the undo record. All bytes outside the selected field must match and the current field must satisfy --expect. Keep the trusted original for each edit. See [security](../SECURITY.md).
