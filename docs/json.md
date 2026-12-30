# JSON v1

Use one-shot `--json` or the `--persistent` protocol for automation.
The human console (`--interactive`) and text formatting are outside the wire contract.
On builds supporting aliases, `first-scan` and `next-scan` return canonical
`scan` and `refine` command names. Type aliases return canonical types.
Agents should keep using canonical names and explicit sessions.
The 1.5.0 console shortcuts, hints, history, colors, `restart`, `sessions`, `status`
and `clear` are interactive only. They add no fields or commands to schema 1.

Use --json and capture stdout separately. Check the process exit code and ok. Parse exactly one UTF-8 document using [the response schema](../schemas/response.json). Values are strings to preserve 64-bit precision. Offsets are lowercase 0x strings relative to the supplied span. Named game results use addressing="absolute" with a numeric pid. matches returns saved observations, not fresh reads. Counts and sizes are bounded JSON integers. Use command names without the session prefix for session subcommands. The result on errors may be absent or empty. Use error.code, message and retryable. Check for an uncertain mutation before recovery. See [exit codes](../skills/yen/references/errors.md). Launcher failure, external termination or a broken pipe can prevent a complete document.

For agent preflight, run `yen doctor --no-path --json` once per trusted launcher,
executable and environment. It skips the directory lookup and returns `cwd: null`
with the same capabilities and access checks as doctor. Plain doctor can include
a private path. The null value alone cannot distinguish omission from lookup
failure. Check the expected version, schema, platform, architecture and source
flags. Session and temporary directory access are separate from runtime support.
Stop on nonzero exit, missing JSON or incompatibility. Repeat preflight after a
bottle change and verify the target independently on every live operation.

Successful searches count all matches even when the page is empty. complete refers to the scan, truncated to the returned subset. Increase --skip by returned_matches with a positive limit to page through a persisted session. An invocation that times out returns exit 8 without installing partial results. The deadline is cooperative, checked periodically during scanning and before saving. Blocking I/O and OS scheduling can exceed it. An external kill has no JSON guarantee.

Named game refine returns invalidated_candidates, the number of prior locations no longer covered by the original eligible allocation. A changed value that fails the filter does not contribute to this count. If all locations expire, the completed result has zero matches. This count covers one invocation. Version 3 game sessions also persist the cumulative number of invalidations for comparisons.

Schema v1 permits additive result fields. Incompatible changes require a version bump, updated fixtures and skill instructions. Example invocations are tested in tests/test.py.

Successful command responses require their operation-specific fields. A command
invoked with --help returns usage instead. For write and restore, require type,
original, value, verified and exactly one locator (offset for a copy or pid for a
game). A preview returns verified=false. Require verified=true for a completed
edit. A verification error can follow a successful write. Never retry automatically.

## Named game observation

Both watch and wait require one numeric candidate and return pid, type and one
observation. Check the command status and ok first. Read the outcome even on
success. Observation is opt-in for real named-game writes and restores with
--verify-for. These modes reject --quiet. Times are integer milliseconds.

| Outcome | Meaning |
| --- | --- |
| changed | First sampled difference from the saved or just-written value |
| unchanged_in_window | All scheduled samples agreed with the expected value |
| matched | A wait predicate was satisfied |
| timeout | The wait completed without a match, exit 0, unlike a scan deadline |
| inconclusive | Missing samples prevented a conclusion or post-edit observation failed |
| cancelled | A console interrupt was handled during sampling |

Example of a successful edit followed by an observed difference:

```json
{"schema_version":1,"command":"write","result":{"pid":123,"type":"i32","original":"75","value":"90","verified":true,"observation":{"outcome":"changed","samples":2,"gaps":0,"elapsed_ms":101,"expected":"90","observed":"42"}},"ok":true}
```

The last valid sample is observed, omitted when samples is zero. For wait,
expected is the comparison value, or stable_for_ms replaces it for stability.
Elapsed time starts at sampling and includes scheduling delays. Gaps count
skipped sample slots. A predicate may match on the first read. Stability starts
with a fresh sample and resets on a difference or missed slot.

Standalone read or identity errors use the existing error envelope. If immediate
verification succeeded but the follow-up failed, ok and verified remain true.
The observation carries inconclusive and error_code. No automatic retry or
rollback occurs. Treat a broken output stream as uncertain. Never infer durable
game state from sampled memory.

## Resuming a search

History returns the active saved summary and a slot-ordered history array with
total_checkpoints and returned_checkpoints. Each reported_event is supplied by
the caller. Evidence marked saved includes type, total_matches, updated Unix
seconds, age_seconds (minimum zero) and saved_value for a singleton.
Health reports eligible_candidates as null until a source is supplied.
A successful probe adds checked_source (file or live), the eligible count and
current_value for a singleton. Probing leaves the restore point intact.

Diff reports changed, unchanged, filtered and expired counts. Their sum is
the earlier count. The standard matches page lists only changed locations
with their later values. Incompatible observations return STALE_SOURCE.
Fork returns the new session name and a standard matches page.

## Behavioral coverage

Baseline reports retained aligned little-endian i32 candidates, coverage
(complete, partial or missing) and excluded candidates (null when unknown).
Complete applies only to the selected source and representation. No candidate
bytes or addresses appear in this response. Forget returns the removed count.

Record appends one frame after a successful read and reports surviving and expired
counts. Groups compares only locations present across the whole trace. The first
frame is the baseline. With no transitions all group counts are zero. The reported
action and optional amount belong to the user. Up and down count sampled changes.
Support counts deltas consistent with a displayed balance, inverse counts opposite
deltas of the requested size, and contradictions count the remainder. Idle expects
zero. Unknown reports are unscored. Missing reads append nothing.

Stable means unchanged throughout. Synchronized and inverse require matching every
known event in the corresponding direction and no unexplained changes. Remaining
traces are increasing, decreasing or mixed by the signs of their nonzero deltas.
Counts preserve ties. No group identifies an editable location.

Suggest returns coverage and a single next observation. Independent change tests
the unobserved direction of a synchronized or inverse tie. Once both directions
are covered, idle tests drift. The command returns evidence_gap if the baseline
is missing, the trace is full, neither group has a tie or those checks have been
exhausted. Suggestions describe possible tests, never causes or write targets.

## Known balance series

`relate --session points --balance 33,23,8,8,42,37 --earned 1 --spent 2`
checks two known one-based baseline ordinals in one behavioral trace against
reported decimal i32 balances, one per frame. IDs are local to that baseline.
Supply only independently identified IDs. The last frame is a held-out earn
or spend. Earlier frames must independently change each operand. Each earn
increases only earned, each purchase increases only spent, and idle changes
neither. Reported amounts must match. Unknown actions leave a gap.

The verdict is consistent, contradicted, overflow or inconclusive. first_issue
identifies the first conflicting or unusable frame (one-based). A consistent
fit leaves uniqueness untested. File alignment still depends on provenance.

Omit one ID to solve for the missing series. If arithmetic and event checks pass,
computed lists mathematical expectations. observed_ids lists up to eight actual
baseline ordinals that also match the separate holdout. survivors counts all
matches, including copies. holdout_rejections counts fits that failed validation.
A tied result preserves ambiguity. within_capture is limited to the sampled data.
No match, excluded candidates, expired locations or a truncated search leave
the result inconclusive. examined counts baseline slots visited, including the
known ID. A failed prerequisite returns the check verdict without an ID list.

## Experimental pair search

Discover reads only saved frames. It returns at most eight explanations in
baseline order. Each includes both IDs and a one-based validation_frame
(baseline is 1). Since 1.3.0, earned, spent and validation_balance all refer
to that final saved frame. The observed operands satisfy
`earned - spent == validation_balance`. Earlier experimental responses without
validation_frame used pre-validation operands. Do not interpret them as final totals. survivors
counts every validated pair visited. pairs_checked includes rejected pairs.
holdout_rejections counts training fits that failed the last event. Real false
positives require independent ground truth. See the [evaluation](performance.md).

Coverage describes capture. The stop field describes the search. truncated
means a candidate, pair or time budget stopped evaluation. A complete search
can still be inconclusive because of partial capture, expired locations or
missing operands. A consistent verdict concerns arithmetic only. Persistence
is always unknown, even when only one explanation survives.

Context returns the new session name, original integer type, total_matches
of one and guarded=true. Session show also reports guarded=true for version 4.
No match returns VALUE_MISMATCH. Multiple matches return AMBIGUOUS_TARGET.
No failure replaces the source or an existing destination.

## Uncertain game edits

When a live transfer fails or immediate verification cannot establish the
result, exit 14 or 15 carries ok=false and retryable=false. The error result
contains mutation="uncertain", requested_bytes and bytes_reported. The latter
is the count returned by the OS. Even a full count cannot confirm final state.
The diagnostic omits addresses and memory contents. A failure before any
transfer has no mutation receipt. Missing output cannot prove nothing changed.

## Stable interface from 1.0

Within 1.x, preserve documented command and option meanings, JSON v1 required
fields and types, numeric strings, exit codes and error codes. Ignore additional
fields. Human output, wording, help layout, test tools, internal file layouts
and experimental `discover` are excluded. Help in JSON retains a usage string.
Announce deprecations in the changelog and command reference for at least two
minor releases before removal in a new major. Safety fixes may reject unsafe
inputs immediately. A breaking JSON change also requires a new schema version.

Use the matching packaged skill. Require the command, type, operator, source
rights and session version in doctor before use. Missing flags grant nothing.
Stop on unknown outcomes. Never infer write permission from recognition of a
session or from a successful search.

Keep private state on its original platform and ABI. 1.x reads valid session
versions 1 through 4 there. Older tools may reject newer formats. Checkpoints
and behavior evidence are local working data, not portable archives. On exit
11 preserve the rejected file, rescan into a fresh name and rebuild evidence.
Never patch a header. File restore needs the untouched original and a new output.
Game restore requires the same live identity, session, guards and expected
value. Refinement changes the restore point. Rescanning cannot recover it.

## Checkpoint selection (1.1+)

A successful named-game session fork with --candidate echoes the one-based
checkpoint ordinal in candidate and returns one match. Require --pid,
--unchanged and a visible first page. Changed bytes fail with exit 6,
expired locations with 13. Guarded branches remain unsupported. Selection
is read-only and preserves the parent. See [commands](../skills/yen/references/commands.md).

## Propagation report (1.2+)

The [propagation workflow](../skills/yen/references/commands.md) returns
result.propagation instead of observation. target is a one-based checkpoint
ordinal. count includes that row. preview has zero samples and no rows.
A real edit reports complete, cancelled or inconclusive. samples counts
whole rounds. gaps counts missed slots. elapsed_ms and optional per-row
first_ms use the end of a round relative to the start of monitoring after
immediate verification. first_ms can be zero. matched_last describes only
the final full round. No full rounds means an empty rows array.

Only complete with zero gaps supports a claim about the sampled window.
An error_code after a verified edit describes a monitoring failure. Keep
the edit receipt and do not repeat the operation. Errors during transfer
or read-back retain the existing uncertain mutation contract.

## Persistent mode

If capabilities reports `result.persistent: true`, run `yen --persistent`
as the sole option. Keep stdin and stdout private to a single trusted client.
The pipe has the same authority as the CLI, including edits and deletion.
There is no listening socket. Never forward untrusted lines. Reject empty
arguments and control characters before serializing each argument array
to prevent a value from adding another option or command.

Send UTF-8 arguments separated by literal tabs, ending each request with LF
or CRLF. Spaces are literal. There is no shell parsing, quoting or escaping.
The limits are 96 nonempty arguments and 16,384 bytes before LF, including
any CR. JSON is automatic. The following Python example uses a private pipe.

```python
import json
import subprocess

with subprocess.Popen(["yen", "--persistent"], stdin=subprocess.PIPE,
                      stdout=subprocess.PIPE) as process:
    for request in [b"version\n", b"doctor\t--no-path\n"]:
        process.stdin.write(request)
        process.stdin.flush()
        reply = json.loads(process.stdout.readline())
        if not reply["ok"]:
            raise RuntimeError(reply["error"]["code"])
    process.stdin.close()
    process.wait(timeout=10)
```

Read one flushed schema 1 response per complete request. Each command has
fresh options, deadlines and target checks. Sessions still use disk. Invalid
frames return INVALID_ARGUMENT and the next line is independent. An error
does not cancel queued lines. Check ok before sending a dependent request.
A clean EOF between requests exits with zero even after command errors.
A partial final line is discarded with exit 14. If a response is lost,
verify the resulting state before deciding what to do. Never replay an edit
automatically.
