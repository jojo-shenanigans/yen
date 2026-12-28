# JSON v1

Use --json and capture stdout separately. Check the process exit code and ok. Parse exactly one UTF-8 document using [the response schema](../schemas/response.json). Values are strings to preserve 64-bit precision. Offsets are lowercase 0x strings relative to the supplied span. Counts and sizes are bounded JSON integers. Use command names without the session prefix for session subcommands. The result on errors may be absent or empty. Ignore it and use error.code, message and retryable. See [exit codes](../skills/yen/references/errors.md). Launcher failure, external termination or a broken pipe can prevent a complete document.

Successful searches count all matches even when the page is empty. complete refers to the scan, truncated to the returned subset. Increase --skip by returned_matches with a positive limit to page through a persisted session. An invocation that times out returns exit 8 without installing partial results. The deadline is cooperative, checked periodically during scanning and before saving. Blocking I/O and OS scheduling can exceed it. An external kill has no JSON guarantee.

Schema v1 permits additive result fields. Incompatible changes require a version bump, updated fixtures and skill instructions. Example invocations are tested in tests/test.py.
