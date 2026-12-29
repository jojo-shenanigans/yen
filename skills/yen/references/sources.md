# Sources

Use --input for a local raw file. Sessions pair equal-length observations by relative offset. Confirm common layout and provenance independently. Fingerprints detect accidental differences only.

For an authorized Windows debugging session, obtain a known private data range and PID directly from the developer or controlled test application. Replace --input with --source runtime --pid PID --base ADDRESS --length BYTES. Confirm the process and birth time with inspect before scanning. Use relative offsets. A range may change during capture. A session rejects a different instance, range or source category. Use snapshot to save the authorized range only when permitted. Known ranges are read-only.

## Named offline game

Confirm explicit permission, the intended game's executable name, and the bottle. Require game_scan and conditional_game_edit on the runtime capability. Use a private session directory and trusted state only. Avoid protected, networked and multiplayer targets. Never guess the process or change permissions.

1. Use scan --game Game.exe --session hp --type i32 --value 100 --limit 0 --json with the observed initial value. Add --pid for multiple instances. No address, base or length is needed. Substitute the actual executable name in every operation.
2. Change the value in the game. Use refine --game Game.exe --session hp --value 75 --json or --decreased if the new value is unknown. If multiple candidates remain, ask for a distinguishing observation before refining again. Use the returned match when total_matches is exactly one. Confirm it changes consistently with the intended game field. Stop on zero, ambiguity or uncertainty. The session holds saved observations.
3. For an explicitly requested change, run write --game Game.exe --session hp --expect 75 --value 90 --dry-run --json. Require success, then repeat without --dry-run. Require verified=true and check the displayed game value. The read-back is immediate and the game can overwrite the field afterward.
4. To undo, use restore --game Game.exe --session hp --expect 90 --json before refining or deleting the session. This restores the last observed value (75). Never substitute another session or retry a mismatch automatically.

Only little-endian integers and floats in private writable data qualify. Default stride equals the type width. Use --align 1 for packed fields. Scans stop at 4,194,304 candidates. Choose an exact value for large games. Unknown scans can exceed this limit. Check invalidated_candidates after refinement. A released or ineligible location drops out of the results. If zero remain, start over. A new process requires a fresh scan. Confirm a sole surviving candidate by another observed change before editing.

Refining replaces the restore point. If gameplay changes the value after a write,
confirm the new value independently and request authorization before restoring.
Never infer the current value from saved matches. A failed read-back leaves the
outcome uncertain. Stop and inspect the target before taking another action.

## Observe without refining

For one confirmed candidate, use [watch or wait](commands.md) instead of repeated
calls. After an authorized preview succeeds, an optional real edit can include
a bounded follow-up in the same invocation.

```sh
yen write --game Game.exe --session hp --expect 75 --value 90 --verify-for 2000 --json
```

Use --verify-for only with real named-game writes or restores. Check verified
first, then observation.outcome. A changed value, cancellation or inconclusive
read leaves the edit committed. Report the evidence, stop and check gameplay.
Never reapply or restore automatically. The saved session still contains the
pre-edit observation. A later watch uses that older baseline.

A checkpoint records saved evidence only. Never pass a slot to write or restore.
Fork against the current source and verify the new session independently.
For dumps, confirm provenance yourself. Equal length cannot prove that two
snapshots belong to the same target.
