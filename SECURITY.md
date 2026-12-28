# Security

Report issues directly to the repository owner through a private organization channel. Include version, platform, minimal synthetic reproducer, observed behavior and impact. Never send real dumps, session files, credentials, local paths or personal data. Avoid public reports until coordinated disclosure.

Use only authorized local data, offline single-player scenarios and developer-controlled debugging sessions. Never elevate privileges, bypass controls, attach to protected targets or edit executable code. The operator must ensure authorization. OS access checks alone cannot establish consent.

Use a trusted private local directory without untrusted concurrent writers, symlinked ancestors, remote mounts or redirected drives. The CLI is not a sandbox or an authorization broker. Do not pass untrusted command lines to a shell. Windows rejects direct UNC paths and alternate data streams. Do not point at devices. Diagnostic output may include the working directory. Restrict access to stdout and snapshots. Delete temporary data under your retention policy.

Input files are opened for reading. Copy edits require matching bytes, exclusive creation and full read-back. An interruption can leave an incomplete destination. No rollback of an external writer, secure deletion, lock across commands or power-loss durability is promised. Never retry blindly. Session checksums detect accidents only. A malicious local writer can forge state. Recheck the live identity, file provenance and actual value independently before acting. Resource caps bound individual allocations but parallel jobs can still exhaust memory. Limit concurrency.
