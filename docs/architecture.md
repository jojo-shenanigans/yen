# Architecture and data semantics

src/main.c parses allowlisted options, dispatches operations, formats results and owns invocation allocations. src/storage.c acquires one bounded buffer, verifies output and persists sessions. src/core.c accepts borrowed byte spans, a typed query, optional prior candidates and a bounded visitor. It has no OS headers or JSON logic. The caller owns buffers throughout both scan passes. The first pass counts and collects one page. Only a persistent scan repeats the operation to allocate and store exact candidate values. A read during capture can observe changes. Both passes use the same captured bytes.

| Source | Read and compare | Persist | Edit |
|---|---|---|---|
| Raw dump or snapshot | Up to 1 GiB, relative offsets | Snapshot and session | Conditional new file |
| Named offline game | Numeric search across private writable data | Sparse session | One verified candidate |
| Windows runtime range | One explicit range up to 16 MiB | Snapshot and identity-bound session | Unsupported |
| Owned test buffer | Core tests only | Caller-managed | Caller-managed |

Windows uses [ReadProcessMemory](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-readprocessmemory) with query and read access, [VirtualQueryEx](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualqueryex) and process creation time. Only committed private PAGE_READONLY or PAGE_READWRITE data in a single region qualifies. Concurrent target changes are possible. The explicit range interface only reads. The named game workflow is described below. Only the controlled test application is used in integration tests.

## Named game sessions

src/game.c resolves the exact executable basename in the current Windows environment. An optional PID disambiguates duplicates. The opened image name, path fingerprint, PID and creation time bind subsequent observations. The first scan visits committed private PAGE_READWRITE data, excludes executable allocations, and scans 1 MiB chunks with overlap for unaligned fields. Only the requested field width or a one-byte stride is supported. Refinement reads candidates in address order, revalidates their allocation and uses the core comparator. Each refinement read starts at the first uncovered candidate. A binary search over sorted addresses trims the read to the last complete field within both the current region and the 1 MiB cap. Gaps inside that span stay in the same read to avoid extra round trips. A successful region query that no longer covers the candidate invalidates just that candidate. Failed queries or reads abort refinement and preserve the previous session. A process identity change still rejects the whole session. Writes and restores still require a valid allocation. A changing target does not provide an atomic snapshot.

Version 2 uses the same header and checksum as version 1. The base field and hash store the image path fingerprint, length is zero, size and end equal the candidate count, and start is zero. Sorted pairs of absolute address and allocation base (two uint64 fields each) replace the bitmap. Packed values follow. The 4,194,304 candidate limit applies before saving. A broad unknown scan can exceed this limit. Session checksums cannot authenticate a file. Use only private state created in the current workflow.

The session preserves the latest scan or refinement, including the pre-edit value. A write requires exactly one candidate, matching session and live bytes, and revalidation of the same private writable allocation. Restore requires the current expected value and reuses the saved bytes. Only real edits request the additional rights required by [WriteProcessMemory](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-writeprocessmemory). The tool never changes protection, suspends the game or injects code. Every successful real edit includes immediate read-back.

## Types and patterns

See [command syntax](../skills/yen/references/commands.md). Initial integer equality scans compare the encoded literal directly against the input bytes, rejecting first-byte mismatches before checking the full width. This also works for unaligned fields and either byte order. Integer widths are bits. Signed representation uses two's complement. Byte assembly and memcpy avoid alignment and aliasing assumptions. Signed order uses a biased unsigned key. Deltas cannot wrap across the range. Deltas must fit the queried type. Between is inclusive and requires ordered bounds before applying tolerance to candidate comparisons. Floats use IEEE binary32/64, C locale and absolute tolerance (default zero). Nonfinite values and invalid booleans fail direct reads and are excluded from scans. Write preconditions compare exact bytes including signed zero. Raw bytes compare lexicographically. Patterns compile once to byte and mask arrays. Each stride tests a complete span, so adjacent and overlapping matches survive. There are no internal chunk boundaries.

## Interactive search state

The console keeps the active session name, game executable, resolved PID and
one previous validated state in memory. Only refinements of the active session
inherit the game. The normal process identity checks still apply. Switching
sessions clears the game selection. No executable name is stored on disk.
A successful refinement transfers ownership of its input state to the console.
This can retain one additional session (up to 128 MiB of bitmap and 256 MiB of
values for a dump). The console reloads the current session before undo and
compares its checksum with the saved refinement result before replacing the file.
This detects accidental changes only. It provides neither authentication nor a
lock between checking and replacing. Use a private directory and a single writer.
Undo restores saved observations, including the restore point. It performs no
target I/O and cannot confirm that a game or allocation is still live.

The console expands numeric and relative shortcuts into ordinary refinement
arguments before validation. Restart creates a separate session and checks
the original PID, process creation time and image fingerprint before scanning.
Neither operation grants write access to the target. Earlier values are
matched by location, independent of the displayed page.

On a compatible terminal, the editor keeps up to 32 input lines in memory
(16,384 bytes each). History may contain private paths or values. It is never
saved by yen and is released on exit. Clearing the screen does not erase
history or terminal scrollback. Completion reads session names through the
same filename validation as `session list`. The editor restores terminal modes
on normal exit. Redirected streams bypass the editor.

## Sessions and restoration

Use an existing private directory with a simple ASCII path and names of 1–48 lowercase ASCII letters, digits, underscores or hyphens. Files are yen-NAME.yen. One writer per session. A sibling .tmp is created exclusively, closed and installed by link or move for initial creation and rename or replacement for refinement. A failed update can leave a stale temporary file. Never remove it while a writer might be active. Delete individual valid sessions explicitly. Quarantine a corrupted file manually.

Version 1 targets 64-bit little-endian hosts. The header contains 17 consecutive uint64 fields in order: version, created and updated Unix seconds, source FNV-1a fingerprint, size, zero-based type index, width, start, exclusive end, stride, big-endian flag, operator index, count, PID, base, length and creation FILETIME. Indices follow capabilities order. Dump identity fields after count are zero. A bitmap follows with one bit per source byte, low bit first, followed by packed candidate bytes in ascending offset order (256 MiB cap) and a 64-bit FNV-1a checksum of preceding bytes. This format is internal. No unrelated source bytes are stored except when every offset qualifies.

Supplying a new dump to refine declares it a related generation. Equal size is required but cannot prove common layout. Runtime matching also requires PID, creation time, base and length. A raw snapshot loses that identity. A restore uses the preserved original as the undo record. All bytes outside the selected field must match and the current field must satisfy --expect. Keep the trusted original for each edit. See [security](../SECURITY.md).

## Bounded observation

Watch, wait and optional post-edit checks open a new query/read handle bound
to the saved instance. The edit handle is closed first. Each sample checks
that the original allocation still covers the typed field before reading its
exact width. The sampler keeps constant additional state and never saves a
session. Existing session size limits still apply at load time.

GetTickCount64 drives absolute deadlines including the final sample. Skip
missed slots without replaying them. The window covers at most 60 seconds and
601 scheduled reads. Ctrl+C and Ctrl+Break request cooperative cancellation
when delivered by the console. A launcher can terminate the process instead.
Reads are not atomic with allocation checks. Reuse at the same address, short
transitions between samples and changes after observation may escape detection.

## Retained observations

Checkpoint v1 files use yen-NAME.SLOT.yen in the same private directory.
A 120-byte prefix stores a little-endian format marker, slot, two 49-byte
NUL-terminated fields for session and reported event, and six reserved bytes.
The checksum covers the session header, prefix, index and values in that order.
The reader validates size and counts before allocating. Exclusive installation
prevents replacement. Eight slots of at most 8 MiB and 65,536 candidates each
bound retention per session. Keep one writer and restrict directory access.
Deleting a parent requires clearing its slots. A fork installs a new session
only after reading the source again and never inherits edit authorization.

New sparse game sessions use version 3. The base field retains the image
fingerprint. The former duplicate hash field counts cumulative allocation
invalidations. Version 2 remains readable with zero prior invalidations as
the baseline. Older binaries cannot read version 3. Diff checks creation time,
source identity, type and layout, then checks for a subset of the original
offsets or address and allocation pairs. It counts expired locations by the
counter delta. Remaining losses were filtered. It cannot identify which lost
address expired or detect reuse at the same address and allocation base.

## Derived balance fixture

The offline test harness in tests/balance.py generates shuffled snapshots privately.
Only the reported action, amount and displayed balance belong in the agent request.
Replay 33 → 23 → 8, refresh, then earn 34 to reach 42. Generate the final purchase
only during validation. The evaluator checks direct, mirrored, noisy, collection
and unavailable variants independently of the agent.

Behavioral frames use exclusive checkpoint files named yen-NAME.bN.yen,
separate from searchable and editable sessions. Use one writer per private
directory. Frames contain sensitive sampled values. Eight 8 MiB slots cap
retention at 64 MiB per name. File inputs and explicit runtime ranges are
limited to 16 MiB. The default --candidates ceiling is 65,536 aligned i32
locations in ascending order and can be lowered. A named game stops at that
ceiling and conservatively reports partial coverage. The cooperative --timeout
defaults to 5,000 ms (1–60,000). Blocking I/O can overrun it.

Behavioral records bind the baseline to each later frame by name, slot, creation
time, source identity and layout. Game locations must remain a subset with matching
allocation bases. Groups walks at most eight ordered lists of 65,536 locations
using one cursor per list. A gap in the stored sequence fails the comparison.
Equal-length files still require independent provenance checks.

## Relationship discovery

Both commands read one validated behavioral trace and never open the target.
IDs count from one in baseline order. Game samples must keep the same address
and allocation. Missing locations are excluded and counted as expired.
Subtraction and inverse operations use widened intermediates and reject results
outside signed i32. The event model covers independent positive gains and
purchases with optional idle periods. It cannot reconstruct a sum over a collection.

Experimental discovery sorts no raw memory and evaluates no user expressions.
It partitions candidates by training behavior, then visits eligible pairs in
baseline order. Only pairs that pass the held-out event yield explanations.
Both operands and the displayed balance come from that same final frame.
One allocation holds at most 65,536 series (2.5 MiB on the
supported 64-bit ABI) beyond the eight bounded frames. The single-threaded
search checks its elapsed-time budget every 128 candidates and pairs. The
default is 5 seconds, with a 60-second maximum. Deadlines are cooperative
and include loading. Blocking file operations can overrun them. Timeout during
loading returns the usual error. Timeout during search reports partial work.

## Guarded four-byte candidates

Context checks up to 4,096 existing aligned i32 or u32 game candidates through
a read-only handle. A nonzero signed displacement in bytes must be a multiple
of four within ±64. Both fields must fit eligible regions of the original
allocation. Out-of-range or unavailable evidence aborts the entire filter.
A unique match must still have its saved value. Creation is exclusive.

Version 4 extends the version 3 sparse game header with eight bytes before
the single location. A signed little-endian i32 displacement precedes the
expected four context bytes. Both participate in the checksum immediately
after the header. Older readers reject this version. Refinement and forking
cannot discard a guard. Start from the original session for another filter.

For a guarded write or restore, the game backend checks the saved numeric
width and edit direction, opens the original process instance and checks
the allocation, context and expected live bytes. A preview stops there using
read-only access. A real edit requests one transfer of exactly four bytes
at the candidate itself. Immediate verification checks allocation, context
and read-back on the same handle. Failure never triggers a retry or rollback.

These are separate operating system calls. The target can change between
checks, after verification, or reuse the same address and allocation base.
A concurrent update to the adjacent word is never part of the requested
transfer. No claim of atomicity or persistence follows from verification.

## Propagation

The single-candidate write path accepts an optional group checkpoint.
The CLI requires an explicit PID, both peer options and either a dry run
or explicit propagation authorization with a bounded verification window.
The game layer rejects mismatched process identities, layouts, overlapping
fields, missing targets, changed values and no-op replacements. Guarded
sessions cannot be substituted for an unchanged game fork.

A read-only handle checks all rows before the existing single-target edit
opens a writer. The writer closes before sampling. All candidates share
one observation window and one deadline per round. Reads within a round
are sequential, not atomic. Changes between baseline, edit and sampling
can be missed or attributed incorrectly. Recheck allocation eligibility
each round. Never infer a write order from equal round timestamps.
The 16-row and 601-round limits bound follow-up to 9,616 field reads.
The session and checkpoint are unchanged. No trace files are required.
