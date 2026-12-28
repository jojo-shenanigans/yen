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
