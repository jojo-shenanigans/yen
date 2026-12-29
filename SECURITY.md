# Security

Email [security@relay.jojo.dev.br](mailto:security@relay.jojo.dev.br) or use
[private reporting](https://github.com/jojo-shenanigans/yen/security/advisories/new)
when available. Follow the [organization disclosure policy](https://jojo.dev.br/security/).
Please allow seven days for an initial response before following up by email.
During development, fixes target the current main branch. Older previews receive no backports.

Please include version, platform, minimal synthetic reproducer, observed behavior and impact. Never send real dumps, session files, credentials, local paths or personal data. Avoid public reports until coordinated disclosure.

Use only authorized local data, offline single-player scenarios and developer-controlled debugging sessions. Never elevate privileges, bypass controls, attach to protected targets or edit executable code. The operator must ensure authorization. OS access checks alone cannot establish consent.

Use a trusted private local directory without untrusted concurrent writers, symlinked ancestors, remote mounts or redirected drives. The CLI is not a sandbox or an authorization broker. Do not pass untrusted command lines to a shell. Windows rejects direct UNC paths and alternate data streams. Do not point at devices. Diagnostic output may include the working directory. Restrict access to stdout and snapshots. Delete temporary data under your retention policy.

Input files are opened for reading. Copy edits require matching bytes, exclusive creation and full read-back. An interruption can leave an incomplete destination. No rollback of an external writer, secure deletion, lock across commands or power-loss durability is promised. Never retry blindly. Session checksums detect accidents only. A malicious local writer can forge state. Recheck the live identity, file provenance and actual value independently before acting. Resource caps bound individual allocations but parallel jobs can still exhaust memory. Limit concurrency.

## Live numeric edits

A process name does not establish authorization. Only use the named game workflow for an authorized offline single-player game in a trusted bottle. Never import sessions or allow another user to modify the session directory. A local attacker could forge the checksum or replace a session. Unique matches can identify the wrong field, and addresses can be reused within one allocation. Back up saves first.

Only explicit write and restore request additional process access. Neither the address nor raw byte payloads can be passed to these commands for game targets. A dry run checks the observed value without requesting write rights. It cannot predict whether a subsequent write will be permitted. Validation, write and read-back are separate operations. A race, partial write or a game update can invalidate the result or corrupt game state. Stop after any failed verification and inspect the game. There is no automatic rollback.

## 1.x review and regression map

Treat argv, filenames, labels, saved state, game values and launcher output
as data. Keep the executable and bottle under operator control. Never copy
a command from a response into a shell. A reported event is a claim by the
caller. A consistent relationship supplies no authorization.

| Boundary and invariant | Negative check or residual limitation |
| --- | --- |
| CLI to JSON and skill | tests/test.py rejects command-like names, flags, ranges and numeric overflow. The session list filters malformed names. tests/agent_policy.py rejects incompatible doctors and unsafe decisions. |
| File to copy | tests/test.py checks failed expectations, dry runs, changed original and exclusive output. A hostile directory or concurrent replacement defeats provenance. |
| Session to summaries | tests/test.py reseals invalid versions, values and guards. Decoding must reject bad structure before use. A valid checksum cannot establish trust. Checkpoints can preserve older private values after refinement. |
| Work to resources | tests/test.py checks page 1001, dense checkpoint rejection, timeout and pair limits. Inspect doctor limits before allocating. I/O deadlines are cooperative. Listing a directory scales with its contents. Bound job count, disk use and launcher runtime externally. |
| Process to observation | tests/live.py checks restarted identities, released memory and gaps. Named targets require committed private read/write pages with non-executable allocation protection. Known address ranges are read-only. No protection bypass or privilege adjustment is supported. |
| Observation to mutation | tests/live.py counts access and transfer width for ambiguous fields, dry runs, stale context, partial transfers and failed verification. A process may reuse an address and allocation base or change bytes between checks. Neither a PID nor an image hash authenticates the game. |
| Evidence to recommendation | benchmarks/agent.py and tests/live.py reject false persistence and unsafe retries. A synchronized cache can mimic the source. Require independent evidence and explicit approval before an edit. |

Keep session directories exclusive to one task. Use doctor --no-path. Keep
launcher logs, observations, addresses and reports private. After verification
remove disposable copies, checkpoints, behavior frames and interrupted files
with the private task directory. Retain originals and backups separately.
Only publish aggregate measurements from synthetic fixtures with separate
approval. Untrusted shared storage, protected processes and atomic rollback
remain outside the supported boundary. Stop if isolation cannot be established.
