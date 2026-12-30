# Search workflows

## Coming from Cheat Engine or Bit Slicer

The main difference is where the search lives. Scripts name the source on each search. The console remembers the game for the active session. In the interactive console, a successful named scan or refinement selects the active session. A session file holds the last set of matches between calls. Keep the same private working directory or pass the same `--dir` every time.

| Familiar operation | yen equivalent | What changes |
|---|---|---|
| Select a process | `--game Game.exe` on the first interactive scan | Add `--pid` for duplicates. Use the Windows CLI for live games. A restart invalidates the session. |
| First Scan / Search | `scan --type i32 --value 100 --session hp` | Choose signed `i32` or unsigned `u32` for four bytes. Float and Double map to `f32` and `f64`. |
| Unknown initial value | `scan --type i32 --unknown --session hp` | Named games cap searches at 4,194,304 candidates. Prefer a known value when possible. |
| Next Scan / narrow results | `75` or `decreased` in the game console, `refine --session hp --value 75` in scripts | The session supplies the type. Relative filters compare against the last saved observation. Use `--op decreased-by --value 25` for an exact drop. |
| Results list | `matches --session hp --limit 10` | Values are saved. Check `total_matches` for the full count. Use `--skip` to page. |
| Undo a search | `undo` in the console | Recover one previous candidate set. For scripts, use `session checkpoint` before refining and `session fork` to filter a fresh observation into a new session. |
| Watch or freeze a value | `watch` or `wait` with a single match | Both sample for a limited time. Neither freezes the value or identifies the instruction that changed it. |
| Edit a result | `write` with `--expect`, `--value` and `--dry-run` to preview | Live edits require one verified numeric candidate. No arbitrary address edits. Use `restore` before the next refinement. |
| String, byte pattern or pointer search | `aob` for byte patterns in files or explicit read-only ranges | Named game scans accept numbers only. There is no text or pointer-chain search. |
| Automate repeated searches | `--json` per command or `--persistent` over private pipes | The persistent process reads tab-separated arguments and returns one JSON line per request. Keep passing the source and session. |

See the [Cheat Engine scan options](https://wiki.cheatengine.org/index.php?title=Cheat_Engine:Memory_Scanning), [Bit Slicer features](https://github.com/zorgiepoo/Bit-Slicer), [yen commands](commands.md) and [live session requirements](sources.md).

## Reproducible workflow

In a fresh private directory, run the separately built yen-sandbox once. These commands use the fixture layout only.

```sh
yen inspect --input initial.bin --json
yen scan --input initial.bin --type i32 --value 100 --session health --limit 0 --json
yen session checkpoint --session health --slot 1 --event start --json
yen refine --input damaged.bin --session health --decreased --json
yen session history --session health --json
yen session diff --session health --slot 1 --json
yen session health --session health --input damaged.bin --json
yen session fork --session health --slot 1 --as bank --input damaged.bin --unchanged --json
yen session delete --session bank --json
yen session delete --session health --slot 1 --json
yen aob --input initial.bin --pattern "D? AD ?? EF" --json
yen compare --input damaged.bin --previous initial.bin --type i32 --align 4 --changed --json
yen read --input damaged.bin --offset 0x100 --type i32 --json
yen write --input damaged.bin --output edited.bin --offset 0x100 --type i32 --expect 75 --value 100 --dry-run --json
yen write --input damaged.bin --output edited.bin --offset 0x100 --type i32 --expect 75 --value 100 --json
yen read --input edited.bin --type i32 --offset 256 --json
yen restore --input edited.bin --original damaged.bin --output restored.bin --offset 256 --type i32 --expect 100 --json
yen read --input restored.bin --type i32 --offset 256 --json
yen session delete --session health --json
```

The first scan counts two hits without listing them. Read the surviving match directly from refine. Use matches to resume from a saved observation. A health change isolates 0x100, with value "75". The sandbox layout confirms it. The pattern starts at 0x130. Require verified=true after real writes and confirm 100 then 75. Compare restored.bin byte for byte with damaged.bin. A scan for u8 255 limited to [0,16) returns zero. Stop there unless you have evidence for changing bounds or type.
