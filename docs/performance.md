# Native baseline

Run `python3 benchmarks/run.py build/yen` on Unix after the Release build. Measurements on Apple M5 Max, macOS 26.6.2, native arm64, Apple Clang 21, -O3 -DNDEBUG, three launches per case. Times include process startup and file reads. No cache flush. Inputs are sparse zero-filled files. Scan seeks aligned u32 1. AoB seeks DE AD ?? EF. Persist includes a second scan, hash, bitmap and session installation. Refine checks changed against the empty candidate set and rewrites state. The last two rows compare 1,000 results with and without JSON on the first 1,000 bytes of a 1 MiB file. Ignore throughput for these and startup. Cold startup skewed the first sample. These figures do not predict dense or translated workloads.

| MiB | operation | median ms | min–max ms | MiB/s |
|---:|---|---:|---:|---:|
| 0 | startup | 4.74 | 3.42–479.84 | 0.0 |
| 1 | scan | 4.30 | 4.12–4.70 | 232.6 |
| 1 | AoB | 4.15 | 3.98–4.58 | 240.9 |
| 1 | persist | 8.34 | 7.72–8.69 | 119.9 |
| 1 | refine | 4.71 | 4.55–5.13 | 212.4 |
| 16 | scan | 25.47 | 25.33–26.87 | 628.2 |
| 16 | AoB | 21.27 | 21.15–21.43 | 752.3 |
| 16 | persist | 64.16 | 63.87–66.07 | 249.4 |
| 16 | refine | 29.80 | 29.45–29.90 | 537.0 |
| 64 | scan | 92.45 | 91.77–95.02 | 692.2 |
| 64 | AoB | 75.38 | 73.14–77.18 | 849.0 |
| 64 | persist | 253.10 | 251.02–255.08 | 252.9 |
| 64 | refine | 110.87 | 110.27–111.56 | 577.3 |
| 256 | scan | 359.80 | 348.58–360.61 | 711.5 |
| 256 | AoB | 289.78 | 282.24–293.82 | 883.4 |
| 256 | persist | 971.27 | 969.14–1006.67 | 263.6 |
| 256 | refine | 438.73 | 438.25–439.95 | 583.5 |
| 1024 | scan | 1413.15 | 1392.17–1422.43 | 724.6 |
| 1024 | AoB | 1150.98 | 1100.10–1154.53 | 889.7 |
| 1024 | persist | 3976.95 | 3879.69–4019.37 | 257.5 |
| 1024 | refine | 1746.66 | 1745.58–1752.45 | 586.3 |
| 1 | --quiet | 2.43 | 2.40–2.94 | 412.0 |
| 1 | --json | 2.83 | 2.45–3.26 | 353.3 |

Peak child RSS (bytes on macOS): 1343782912

## Agent replay

Run `python3 benchmarks/agent.py build/yen build/yen-sandbox` on native Linux
or macOS. CTest runs the offline byte and decision checks. For token counts,
use a separate environment with `tiktoken==0.12.0` and append `--tokens`.
The first tokenized run needs the public o200k_base vocabulary or a populated
TIKTOKEN_CACHE_DIR. No transcript is sent to a model.

To compare against the release, build tag v0.3.1 in a separate checkout and
run the **current** script with its two executables and
`--baseline --skill /path/to/v0.3.1/skills/yen --tokens`. Use the same host.
The legacy diagnostic path is normalized to /fixture before counting.

The table isolates the agent preflight and skill changes before adding the observation commands.

| Cold scenario | Required decision | Calls before → after | Tokens before → after |
| --- | --- | --- | --- |
| Unique | Seek confirmation of 75 at 0x100 | 6 → 4 | 1,231 → 836 |
| Ambiguous | Request another observation for two matches | 5 → 3 | 1,157 → 762 |
| Zero | Stop with zero matches | 5 → 3 | 1,157 → 762 |
| Stale | Stop on a changed input size without retrying | 6 → 4 | 1,546 → 818 |

Measured on macOS arm64 with the GPT-4.1-2025-04-14 tokenizer profile.
The fixed wrapper counts each loaded Markdown file, space-joined yen command
and UTF-8 stdout document separately, including output newlines. It excludes
chat framing, model reasoning, launcher diagnostics and user prose. These are
scripted decisions for one synthetic request per case with zero retries.
Costs describe the replay, not measured behavior of a deployed agent.

Cold cases include SKILL.md, preflight and initial file inspection. The task
supplies the type and fixture names. Only the legacy stale case needs the error
reference because the current skill covers STALE_SOURCE inline. The total fell
from 5,091 to 3,178 tokens (37.6%). Charging both versions for that reference
would bring the new total to 3,511 (31.0% savings). Both clear the 30% suite
target without another JSON format.

Warm cases reuse trusted setup and exclude the initial skill load. The original
three-command example returned 238 + 206 + 192 = 636 bytes. Both binaries can
reach the same unique candidate in two calls with 172 + 206 = 378 bytes and
145 tokens including commands. The optimized baseline already uses this path.
Each JSON line includes elapsed wall time and the maximum child RSS in bytes
across yen calls, excluding fixture creation and tokenization. Compare repeated
runs on the same system. These tiny fixtures do not predict live scan costs.

With watch and wait listed by doctor and the monitoring guidance in SKILL.md,
the same four cold replays measured 856, 782, 782 and 838 tokens respectively
(3,258 total, 36.0% below v0.3.1). This measures discovery overhead. Live
monitoring has a separate check in tests/live.py that bounds the tested UTF-8
JSON responses to 512 bytes, including the final newline. The CLI returns one
document for the entire observation window.

With checkpoint and resume guidance, the four cold replays used 888, 814,
814 and 870 tokens (3,386 total, 33.5% below v0.3.1). These cases include
discovery but do not run the optional checkpoint workflow.

## Behavioral follow-ups

Run `python3 benchmarks/discovery.py build/yen`. After the same two purchases,
a scripted generic user repeats two more purchases before a gain and idle check.
The guided replay follows the next distinct action. Both request a suggestion
at each step and finish with the same two synchronized candidates. Counts cover
the baseline, records, suggestions and final groups response, including newlines.

| Replay | Follow-up turns | CLI calls | JSON bytes |
| --- | ---: | ---: | ---: |
| Generic | 4 | 13 | 2,256 |
| Guided | 2 | 9 | 1,562 |

These macOS arm64 fixture results depend on the scripted choices. They do not
estimate how often real users would repeat a purchase or uncover a source.

With the behavioral commands and skill guidance, the four cold agent replays
used 921, 847, 847 and 903 tokens (3,518 total, 30.9% below v0.3.1).

## One missing operand

Run `python3 benchmarks/relations.py build/yen`. This six-frame synthetic replay
compares compact JSON columns already available to an agent with one complete
relate stdout document. Both assume capture is complete. Exclude input commands
and acquisition costs. The table has no envelope, labels or verification result.

| Columns | Table bytes | Response bytes |
| ---: | ---: | ---: |
| 4 | 68 | 336 |
| 32 | 592 | 338 |
| 1,024 | 26,120 | 342 |

A few known columns cost less to present directly. Search saves output when
many columns remain and avoids transmitting unrelated values. Byte savings
depend on value widths, surviving ties and frame count.

## Experimental pair discovery

**Decision for v0.8 — no-go for stabilization.** Keep `discover` read-only and
experimental. In the cache-only case, a unique pair satisfied every equation
and the held-out event despite neither field being a persistent source.

Run `python3 benchmarks/relations.py build/yen` to reproduce the following
counts. Each row uses ten deterministic shuffles of 128 aligned i32 fields,
six frames and the same reported balances. The evaluator knows the direct
operands. The CLI sees only the snapshots, action reports and balances.

| Fixture | Direct pairs recovered | Other pairs surviving | Held-out rejections | Inconclusive runs |
| --- | ---: | ---: | ---: | ---: |
| Zero starting expenses | 10 | 0 | 0 | 0 |
| Nonzero starting expenses | 10 | 0 | 0 | 0 |
| Collection-derived expenses | 0 | 0 | 0 | 10 |
| Both sources unavailable | 0 | 0 | 0 | 10 |
| Direct pair and correlated mirror | 10 | 10 | 0 | 0 |
| Copy diverging on final purchase | 10 | 0 | 10 | 0 |
| Cache only | 0 | 10 | 0 | 0 |

Other surviving pairs are false positives if interpreted as source identities.
The mirror adds the same constant to each operand. The held-out purchase cannot
distinguish this shift. The evaluator counts arithmetic explanations separately
from source identities. Shuffling tests order dependence, not generalization
to other games. Require independent evidence of persistence before considering
a stable source-identification interface.

With both relationship commands available, the four cold agent replays used
929, 855, 855 and 911 tokens (3,550 total, 30.3% below v0.3.1).

With context filtering, the four cold agent replays used 915, 841, 841 and
897 tokens (3,494 total, 31.4% below v0.3.1).

## Matrix v1

The versioned fixtures in tests/sandbox.c and tests/balance.py (seed 11)
drive benchmarks/agent.py and tests/live.py. Require assertions. CTest gates
the four comparable decisions and separately scores resume, the 67 minus 30
relationship and a synchronized second pair. The last case requires an
inconclusive decision. Neither a held-out event nor an immediate read-back
proves persistence. The four comparable cold cases cost 3,498 tokens versus
5,091 on 0.3.1. With token counting enabled each must stay within 950 tokens.
Offline checks always enforce call and byte ceilings. No model is required.

Run the instrumented Wine suite as in docs/compatibility.md. Set YEN_TOKENS=1
with the same cached vocabulary to include live token counts. Only share the
aggregate JSON lines beginning with {"matrix". The live rows measure the
decision operation on prepared state, excluding setup and independent probes.
A cold row adds the measured doctor invocation and the skill, launcher and
source references. Warm assumes these are loaded. Both reuse the same observed
edit. No extra edit is performed for scoring. A partial transfer terminates
the case. A separate test reads the field before exercising recovery.

Elapsed milliseconds include launch. Peak bytes measure the largest direct
child RSS, excluding other Wine processes. Timing and RSS vary by host and
are diagnostic. Turns count scripted user inputs, one per task or six reported
balances. The harness checks observed outcomes, access and write calls rather
than predicting how a particular model will behave.

## Sequential Wine agent workflow

Use the launcher and bottle from [compatibility](compatibility.md) with the
production CLI build and test sandbox.

```sh
python3 benchmarks/agent_live.py "$CX_WINE" --bottle "$BOTTLE" \
  "$PWD/build-win/yen.exe" "$PWD/build-win/yen-sandbox.exe"
```

The [skill client](../skills/yen/scripts/yen_client.py) runs doctor first.
The benchmark waits for each response, checks the PID and decision, then
uses the fixture's known unchanged observation for refinement. It runs the
dense and sparse pairs in private sessions and compares all four JSON
responses across modes. It alternates mode order and discards one warm-up
pair. Each row shows seven-trial medians in ms on CrossOver Preview 20260702,
Games bottle, macOS 26.6.2, Apple M5 Max, Zig 0.14.1 Windows x64 -O2.

| Run | Launch mode | Doctor | Four requests | Total including exit | Total range |
|---|---|---:|---:|---:|---:|
| 1 | Separate | 295.348 | 1372.068 | 1670.627 | 1654.954–1715.014 |
| 1 | Persistent | 290.798 | 181.825 | 478.592 | 469.252–486.752 |
| 2 | Separate | 291.038 | 1368.310 | 1657.685 | 1642.190–1689.656 |
| 2 | Persistent | 290.396 | 182.145 | 476.296 | 471.403–481.549 |

Doctor pays for the first process launch in both modes. The four-request
column excludes preflight and final persistent shutdown. Total includes
both. Medians are independent. The earlier queued benchmark omitted doctor.
These scripted runs exclude model latency, player input and cold bottle startup.
