# Changelog

## 1.5.0 · Local development

- Enter a value or a relative filter to refine a search. See how many locations
  were filtered or invalidated, compare a survivor's previous and current values,
  and get a suggestion for the next observation.
- Recall commands with Up and Down, complete names with Tab, and disable
  terminal colors with `--no-color` or `NO_COLOR`.
- Inspect the active search with `status`, list `sessions`, and `clear` the screen.
  Use `restart NEW_NAME VALUE` to start another search without replacing the old one.

- Search with familiar command and type aliases. Read match counts and values
  in plain text or continue using the existing JSON v1 contract.
- Use `yen --interactive` for an active session, a remembered game process and one level of search undo.

## 1.4.0 · Local development

- Run `yen --persistent` to reuse one process across sequential requests.
  The [pipe protocol](docs/json.md) accepts tab-separated arguments and
  returns one schema 1 JSON response per complete line. One-shot commands
  remain available.
- Use the [agent client](skills/yen/references/crossover.md) for repeated
  Wine scans. Wait for each response before sending dependent commands.
  If a response is lost, verify state before retrying an edit.
- Speed up initial integer equality scans and reduce memory reads during
  refinement by limiting each read to the last candidate in its batch.
  See the [synthetic benchmarks](docs/performance.md).

## 1.3.0 · Local development

- Report observed `earned`, `spent` and `validation_balance` from the same
  final saved frame in experimental [discover](docs/json.md).
  Each explanation includes a one-based `validation_frame`.
- Migrate clients that adjusted pre-validation operands. The final event is
  already included. Candidate IDs, search limits and write permissions are unchanged.

## 1.2.0 · Local development

- Preview a [propagation test](skills/yen/references/commands.md) on 2–16
  checkpoint candidates. Require explicit authorization for one live write.
- Report first matches, final matches and missed samples in one shared window.
  A failed observation preserves the verified write receipt. No automatic
  retries, peer edits or rollback.

## 1.1.0 · Local development

- Select one unchanged numeric game checkpoint row by ordinal in a fresh fork.
  Existing write, restore and guarded-session restrictions still apply.

## 1.0.0 · Stable agent tooling

- Define the 1.x CLI, JSON v1 and session compatibility contract (JOJ-688).
- Measure cold and warm decisions, including inconclusive evidence (JOJ-689).
- Document trust boundaries and test command-like session names (JOJ-690).
- Check validation permissions and rehearse reproducible packages (JOJ-691).

Use the matching skill. Experimental `discover` remains outside the stable
contract. See [compatibility and recovery](docs/json.md) before upgrading.

## 0.9.0 · Development preview

- Reproduce duplicate counters beside a changing field and measure write ranges in the sandbox (JOJ-685).
- Narrow existing i32 or u32 candidates with read-only `context` and refuse ambiguous matches (JOJ-686).
- Recheck guarded writes and restores, and report uncertain transfers without retrying (JOJ-687).

Guarded sessions use format v4 and require Yen 0.9.0 or later. Separate checks
and writes cannot prevent a target from changing between calls.

## 0.8.0 · Development preview

- Validate earned minus spent across aligned i32 observations and a separate held-out action (JOJ-682).
- Search for one missing operand and distinguish computed expectations from observed matches (JOJ-683).
- Evaluate bounded pairs with experimental `discover`, preserving ties and reporting incomplete coverage (JOJ-684).

Relationship checks read saved evidence only. Synchronized caches can pass validation.
The [evaluation](docs/performance.md) records why pair discovery remains experimental.

## 0.7.0 · Development preview

- Replay a derived balance with shuffled layouts, noisy copies and a held-out purchase (JOJ-678).
- Capture a bounded baseline before the first action, independent of the display scan (JOJ-679).
- Record player reports and group sampled changes without exposing candidate addresses (JOJ-680).
- Suggest an independent action or idle check for tied behavior and report evidence gaps (JOJ-681).

Behavioral frames contain private data. Use `forget` to remove them independently of editable sessions.
Discovery covers aligned little-endian i32 values and cannot establish which field controls a balance.

## 0.6.0 · Development preview

- Retain up to eight immutable checkpoints per session with explicit cleanup (JOJ-675).
- Fork a checkpoint against a fresh source with an independent restore point (JOJ-676).
- Resume with history, health checks and diffs that distinguish filtering from expiration (JOJ-677).

Game sessions now use format 3. This build reads format 2, but older binaries cannot read format 3.

## 0.5.0 · Development preview

- Reproduce delayed value resets in the controlled game fixture (JOJ-671).
- Watch one candidate through a bounded read-only sampling window (JOJ-672).
- Wait for a transition or a stable value in one invocation (JOJ-673).
- Report optional post-edit observations separately from immediate verification (JOJ-674).

## 0.4.0 · Development preview

- Benchmark agent decisions, tool calls and token costs against v0.3.1 (JOJ-668).
- Check capabilities and access without disclosing the working directory with `doctor --no-path` (JOJ-669).
- Use counts and refinement results directly to reduce calls and skill loading (JOJ-670).

## 0.3.1 · 2026-12-28

- Accept explicit `--source dump` for file writes and restores.
- Report `IO_ERROR` (exit 1) for directory inputs on Windows, matching POSIX.

## 0.3.0 · First public version

- Find changing values in snapshots or a running offline game without knowing an address.
- Refine the search, preview a conditional edit and restore the last observed value.
- Ship a Windows x64 CLI and a standalone agent skill targeting JSON schema 1.

- Validate successful JSON responses by command, including live edits.
- Test session decoding, CLI argument parsing and restoration after a new observation.
- Include offline documentation, licenses and the source revision in distribution archives.

## 0.2.1 · Development preview

- Keep valid candidates when other allocations disappear during refinement.
- Report invalidated candidates independently of filter mismatches.

## 0.2.0 · Development preview

- Find a numeric value by observation in an authorized offline game.
- Preview, verify and restore a single conditional edit using the same session.
