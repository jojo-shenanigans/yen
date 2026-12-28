# Recovery by exit code

0 includes an empty result. Require complete=true for searches. 1 means I/O failure, including a directory supplied as input or an existing destination. Use a regular input file and a fresh output name. 2 includes unknown types such as i24. Check capabilities. 3 means missing file or terminated process. Verify the source. 4 means permission denied. Stop without elevation. 5 means the field exceeds the source. Recheck offset and width. 6 means the expected bytes differ, for example expecting 76 after damage. Re-read before deciding whether to proceed.

7 means missing or conflicting session. Check session list and directory. 8 means timeout. Reduce the range or increase the deadline. 9 means unsupported, including runtime on a native macOS build. 10 means internal failure. 11 includes truncated sessions or invalid typed data. If matches encounters a nonfinite float or invalid boolean on the requested page, it fails the page instead of skipping the value. Session show reports metadata only. Quarantine bad state and start fresh. 12 means reduce input, range or candidate volume. 13 means stale identity, size or restore context. Confirm provenance and start over. 14 and 15 indicate incomplete output or failed verification. Discard partial copies. If interrupted, inspect original and destination before any retry. Remove a leftover .tmp only after confirming no writer is active.

16 means an ambiguous process or a candidate count other than one. Confirm the exact executable and PID, or refine the observation. An incomplete live write or failed read-back can leave changed data. Check the game before deciding how to recover.

For watch and wait, stop on an error and keep the saved session unchanged.
A wait outcome of timeout means the sampled condition was not met. Cancellation
or gaps can make the observation inconclusive. After an edit, verified=true
with observation.error_code means immediate verification succeeded but monitoring
failed. Report both facts and do not retry the edit.

For mutation="uncertain", report the requested and reported byte counts and
stop. Never repeat a write or restore automatically. Inspect fresh evidence
before discussing recovery, even if the byte counts agree.
