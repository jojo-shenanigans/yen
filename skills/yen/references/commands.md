# Command reference

## Interactive searches

For humans, `yen --interactive` accepts one command per line in the current private
directory. Use `help` for examples and `exit` to quit. Enclose an entire argument
in double quotes for spaces. There are no escapes or shell expansions.
Each line accepts up to 96 arguments and 16,384 bytes before LF.

- `first-scan` and `next-scan` are aliases for `scan` and `refine`.
  The type aliases `4bytes`, `float` and `double` mean `i32`, `f32` and `f64`.
  Use `u32` for unsigned four-byte values. Aliases also work outside the console.
- Name the first scan with `--session NAME`, or resume with `use NAME`.
  Successful scans and refinements activate their session. Omit `--session` on
  `refine`, `matches` or `session show` to use it. For a live search, the console remembers
  the executable and resolved PID for subsequent refinements of that session.
  The prompt displays the saved selection, for example `yen[hp | Game.exe | PID 1234 | 1 candidate | 0x1234abcd = 75]>`.
  A single candidate shows its absolute game address or relative file or runtime offset
  and its last saved value. The count includes all saved candidates regardless of the page limit. It updates after
  a successful scan, refinement, undo or session selection. The prompt does not poll the game.
  After switching with `use NAME`, specify `--game` again on the first refinement.
  Always provide file inputs and explicit runtime ranges.
- Enter `75` instead of `next-scan --value 75`, or enter `changed`, `unchanged`,
  `increased` or `decreased`. For snapshots, try `75 --input damaged.bin`.
  A refinement distinguishes filtered locations from invalidated allocations.
  For one survivor it compares the previous and current values at that location.
- `status` summarizes the saved search. `sessions` lists names in the current
  directory and marks the active session with an asterisk. Switch with `use NAME`.
- `restart armor 50` starts a fresh exact search named `armor` on the same game
  instance with the active type and alignment. A new name is required. For a
  file, use `restart armor 50 --input initial.bin`. It searches the full file.
  Explicit runtime ranges require a new `first-scan`. After restarting a game,
  start a new session with `first-scan --game Game.exe` and the new search options.
- On supported terminals, Up and Down recall up to 32 lines. Tab completes
  commands, options, types, operators and session names. Ctrl+C cancels the
  line. `clear` clears the screen while preserving history and session state.
  Use `yen --interactive --no-color` or set `NO_COLOR` to disable colors.
  Redirected streams and basic terminals use plain lines without key bindings.
- `undo` restores the session immediately before the last successful refinement,
  including its saved values. It never edits the source. Switching sessions,
  starting a successful new scan or exiting clears undo. Keep one writer per session.
- Use ordinary commands outside the console for edits, other directories or
  automation. The console rejects `--json` and `--quiet`.

## Scripts

Use --limit 0 for counts and a small positive limit when a surviving value matters.
A complete search can have a truncated page. For a named game refinement, subtract
total_matches and invalidated_candidates from the previous total to count filtered
locations. Report both losses when mixed. For example, 5 prior, 1 surviving and 2
invalidated means 2 filtered. If all expired, check process and allocation lifetime.
If valid candidates failed the filter, revisit timing, bounds and type. Stop on zero
or stale identity. Never treat saved matches as a current read.

For repeated calls, check `result.persistent` in capabilities. If true, launch
`yen --persistent` with private pipes. Validate each argument before joining
with tabs. Reject empty arguments and control characters, including tabs and
newlines. Send one UTF-8 line ending in LF, flush and read one JSON line.
No shell quoting or escaping applies. Limit each request to 96 arguments
and 16,384 bytes before LF. Stop on errors and close stdin to exit. Never
queue dependent edits or retry a missing response automatically.

For single commands, append --json to every invocation. Use COMMAND --help to list options. --quiet suppresses successful output and conflicts with --json. --no-color is accepted. There is no color by default.

- inspect takes --input FILE or the runtime group. snapshot also requires --output NEW.
- read requires --type T --offset N. write adds --expect OLD --value NEW --output NEWFILE. restore replaces --value with --original FILE. Both support --dry-run and optional --source dump. Explicit runtime ranges are read-only.
- scan takes --type T and --value V (eq by default) or --unknown. Add --session NAME for persistence. --op accepts eq, ne, gt, ge, lt, le, between (add --high V) or unknown.
- refine needs --session and a new observation. Use an initial filter or changed (default), unchanged, increased, decreased, increased-by or decreased-by. The last two need a nonnegative --value. Use --op NAME or the flags --changed, --unchanged, --increased, --decreased. compare needs --previous FILE and --type, uses relative filters only and never updates a session.
- aob needs --pattern with space-separated hex pairs. Each ? masks a nibble. Quote the entire pattern. Empty and entirely masked patterns fail. --max-pattern lowers the 256-byte cap. Overlapping hits count.
- scan, compare and aob take --start inclusive, --end exclusive and --align stride from start (default 1). Search and refine accept --timeout in milliseconds, 0 disables it. Use --limit 0 through 1000 (default 20) and --skip by match count, including with matches.
- session list, session show, matches and session delete use the working directory or --dir. Except for list, supply --session NAME. Use the same directory for scan and refine.

Use i8/u8, i16/u16, i32/u32 or i64/u64 for signed/unsigned whole numbers. Decimal and 0x hex are supported. For example use i32 for signed counters, f32 or f64 for fractional coordinates, bool for one byte 0/1, bytes for exact pairs. Default little endian. Set --endian big for big endian numbers. Float searches accept absolute --tolerance. For between, --value must be at most --high. Tolerance applies only when comparing candidates. Use --width N for bytes when no literal determines length.

For scan, refine, write and restore, --game NAME.exe selects the [named game workflow](sources.md) instead of a dump or explicit span. Supply --session on each call. The session determines type and address after scan. Do not combine it with --input, --offset, --output, --base, --length or --original.

## Observe a named game

Use one trusted session with exactly one numeric candidate. Check that doctor
lists the command. Use --json and keep the launcher and bottle fixed.

```sh
yen watch --game Game.exe --session hp --duration 5000 --interval 100 --json
```

Watch compares fresh reads to the saved value. It stops on the first difference,
including one present at startup. Report only the observed window. Treat gaps,
cancellation and failed reads as missing evidence. Never edit to keep a value
in place. Neither observation command refines the session.

```sh
yen wait --game Game.exe --session hp --decreased --timeout 10000 --json
yen wait --game Game.exe --session hp --value 75 --timeout 2000 --json
yen wait --game Game.exe --session hp --stable-for 500 --timeout 3000 --json
```

Choose one predicate. Changed (default), increased and decreased compare with
the saved observation. Use --changed, --increased or --decreased. Use --value
for exact equality or --stable-for for a run of equal fresh samples. Inspect
result.observation.outcome. Only matched satisfies a wait. A timeout is a
successful command with an unmet condition. Do not poll or retry automatically.

All times are integer milliseconds. The default window is 5000 and the default
interval is 100. Use 10–1000 for --interval. The window must cover at least
one interval, at most 60000 ms and at most 601 samples including both ends.
A stability period must fit within the window and span at least one interval.

## Resume or branch

Use the same private directory and --session NAME for every command below.
Check capabilities before using these commands with older binaries.

- Before an action, run `session checkpoint --slot 1 --event start`. This copies the last saved state without reading the target. Optional event labels follow session naming rules. Omit secrets. Slots 1–8 are exclusive, each limited to 65,536 candidates and 8 MiB.
- Resume with `session history --limit 2`. Page by slot with --skip. Inspect saved candidates with `matches --slot 1`. The event is a user report. Age refers to the saved observation.
- Run `session health` with the original --game, --input or runtime range for a fresh read. Without a source eligibility is unknown. Stop on stale identity or zero eligible candidates. Confirm the intended field independently before editing.
- Run `session diff --slot 1 --limit 0` for counts against the active session. Add --to 2 to compare against a later checkpoint. Page changed values with --skip and a positive --limit.
- Run `session fork --slot 1 --as bank --unchanged` with a fresh source to keep the unchanged candidates in a new session. Standard refinement filters apply. Omitting the filter keeps every eligible candidate. The new observation becomes the branch restore point.
- Delete each retained slot explicitly with `session delete --slot 1` before deleting its parent. Branches have independent lifetimes. There is no automatic eviction.

## Behavioral baseline

Before the first action, optionally run `yen baseline --session points --game Game.exe --json`.
Use --input or a verified runtime range instead for a known snapshot. Keep running
the normal typed search independently. Without a source, baseline reports coverage.
Missing or partial evidence cannot rule out a source. Keep the directory private.
Run `yen forget --session points --json` to remove behavioral frames only.

After a reported action run `yen record --session points --game Game.exe --event spend --amount 10 --json`.
Choose earn, spend, idle or unknown. Omit uncertain amounts. Positive whole amounts
up to 4294967295 are optional except for idle, which rejects them. After a gap use
unknown for the next successful sample. Keep the same instance or matching file
layout. Stop after seven events. Use `yen groups --session points --json` for
counts and event evidence. Never use a group to authorize a write.

For tied behavior call `yen suggest --session points --json` before asking for
another action. Ask for the indicated independent gain, purchase or idle refresh
only if the user can safely perform it. Never automate play. Record the actual
outcome. On evidence_gap, report the reason and stop. Neither synchronized
movement nor a recommendation proves which field controls the display.

For two known baseline ordinals use `yen relate --session points --balance 33,23,8,8,42,37 --earned 1 --spent 2 --json`.
Use the actual reported values in frame order. Reserve a separate final purchase
or gain after observing both actions independently. Never infer persistence or
permission to write from arithmetic agreement.

With one known operand omit the other ID. Limit baseline slots with --candidates
(1–65536, default 65536). Treat computed as a prediction only. Use observed_ids
and survivors for evidence. Stop on ties, partial coverage or no surviving fit.

### Experimental balance discovery

When neither operand is known, capture a baseline and record each action,
including idle refreshes. Keep one separate gain or purchase for validation.
Use `yen discover --session points --balance 33,23,8,8,42,37 --json` with the
actual displayed sequence. No addresses are needed. The default caps are
65,536 candidates, 4,096 pairs and 5,000 ms. Set --candidates and --pairs to
1–65,536 and --timeout to 1–60,000 ms.

Read earned and spent directly at validation_frame (one-based, baseline is 1).
Check that earned minus spent equals validation_balance and the last reported
balance. Stop on mismatch. The final event is already included.

Report coverage, truncation, ties and validation failures. Treat every surviving
pair as an observed explanation. A cache may be the only fit. Never use an ID
as an address, a write target or evidence of persistence. Stop if inconclusive.

## Distinguish duplicates

For aligned four-byte integer game candidates, use a known nearby field as
read-only evidence. For example, `yen context --game Game.exe --session hits --as selected --relative 8 --value 29 --json`
tests the same integer type eight bytes after each candidate. Use a nonzero
multiple of four within ±64 bytes. Both fields must share the allocation.
Supply an unused destination and at most 4,096 candidates. Stop on ties or
stale evidence. A matching neighbor may belong to a copy. Independently verify
the field and obtain explicit authorization before any edit.

Use the guarded session name for an independently authorized write or restore.
Preview with --dry-run and the expected live value. Both operations recheck
the saved condition. The context field is never part of the write. If the
condition changes, stop and verify the target again from the original search.

## Explicit selection (1.1+)

For an authorized single-field experiment, checkpoint first. Read the slot
with matches and confirm the intended row. Count from 1 across the entire
slot, including skipped rows. Use the actual PID and a fresh destination.

`yen session fork --game Game.exe --pid 123 --session hp --slot 1 --candidate 2 --unchanged --as trial --json`

Require a single returned match with the same offset, type and value.
Selection does not establish authority. Never pass an address or ordinal to
write or restore. Follow the [live checks](sources.md) on the new session.

## Propagation test (1.2+)

Only for an explicitly authorized experiment in a trusted offline game. Get
approval for the exact target, expected value, replacement and monitoring
window. A request to inspect or distinguish candidates alone permits no edit.
Use a private directory. Checkpoint 2–16 non-overlapping numeric candidates
with the same value. Review the slot and create a single unchanged fork as
above. In this example trial is candidate 2 of hp slot 1.

```sh
yen write --game Game.exe --pid 123 --session trial --expect 75 --value 90 --peers hp --peer-slot 1 --dry-run --json
```

Require verified=false, propagation.outcome=preview, target=2 and the expected
count. Recheck the fork's address and value. Stop if any detail differs.
Only with explicit permission, replace --dry-run with
`--authorize-propagation --verify-for 2000 --interval 20`. Execute once.
Peers include the target. Only the fork is written. Keep the fork unchanged
for a separately authorized restore. Never rotate through targets on failure.

Require verified=true for immediate read-back. Inspect propagation.outcome
before interpreting rows. Report non-target ordinals with first_ms and
whether matched_last is true. Missing first_ms means no match was observed.
Report incomplete windows as inconclusive. A match does not prove direction,
authority, thread ownership or persistence. Never retry or undo automatically.
