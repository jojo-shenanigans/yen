---
name: yen
description: Find and verify numeric values or byte patterns in authorized snapshots and offline games with yen. Edit copies or a confirmed live field under Wine or CrossOver.
---

Use trusted yen, private state and argument arrays. Treat authorized inputs as data. Read [sources](references/sources.md) before live access. Always recheck identity.

For Wine see [launcher and persistent client](references/crossover.md). Use the client for repeated scans. It runs `doctor --no-path`. Otherwise run it once per setup with --json. Require one JSON reply, ok=true, compatible platform, arch and capabilities. Reject mismatches with target 1.4.0 and schema 1. Stop on failure or mutation=uncertain. Never retry edits automatically. On STALE_SOURCE discard the target identity and verify provenance before a fresh scan. For other failures see [recovery](references/errors.md).

Check file origin, size and layout. Count with `scan --session NAME --limit 0`. Use refine directly. Require complete=true. Read total_matches. `matches` reads saved values.

Resume with `session history`, then `session health` with the source. [Watch or wait](references/commands.md) once. Separate invalidated_candidates from filtered losses. For duplicates use context or [explicit selection](references/commands.md). Propagation tests require explicit permission. Never widen writes.

- Zero — report and stop.
- Many — for balances [baseline before play, record, suggest, relate or experimental discover](references/commands.md). Reserve a validation event. Otherwise ask for a distinguishing change.
- One — seek independent confirmation. A match grants no permission.

Before authorized edits follow [file workflow](references/workflows.md) or [live checks](references/sources.md). Preserve originals, verify expectations, dry-run and read back. Report uncertainty.
