[![yen by Jojo’s Shenanigans](docs/banner.png)](https://jojo.dev.br/)

**yen** is a command-line memory editor for offline games. Start with a number you can see on screen. Change it in the game, then search again to find where it lives in memory.

[Commands](skills/yen/references/commands.md) · [CrossOver and Wine](docs/compatibility.md) · [Agent Skill](skills/yen/SKILL.md)

See the [1.x compatibility contract](docs/json.md) before automating edits.

For repeated calls under Wine, launch `yen.exe --persistent` once. Send one
tab-separated argument list per line and read one JSON response before sending
the next request. See the [pipe protocol](docs/json.md).

## Which 100 is your health?

Your current health and maximum health both start at **100**. Take a hit and only one drops to **75**.

Try it without a game. Build `yen` and `yen-sandbox`, add both to your PATH, and run this in an empty directory.

```sh
yen-sandbox
yen scan --input initial.bin --type i32 --value 100 --session hp --limit 0 --json
yen refine --input damaged.bin --session hp --decreased --json
```

The sandbox creates five snapshots. The first scan finds two matches. After the hit, only the value at `0x100` dropped to `75`.

To keep both possibilities, run `yen session checkpoint --session hp --slot 1 --event start --json` before refinement. [Fork the saved search](skills/yen/references/workflows.md) to find the unchanged maximum or resume with `yen session history --session hp --json`.

You can also [search for byte patterns, compare snapshots, and edit a copy](skills/yen/references/workflows.md). The original file stays intact.

## When the displayed balance is calculated

Before the first purchase, capture a behavioral baseline. Record purchases,
idle refreshes and an independent gain. Reserve the final action for validation.
[Check a known relationship or try experimental discovery](skills/yen/references/commands.md).
A synchronized cache can pass every check. See the [evaluation](docs/performance.md)
before interpreting a match. Neither command authorizes an edit.

## In a running game

Replace `Game.exe` with the name of your game’s Windows executable. On Wine or CrossOver, run yen in the same prefix or bottle as the game.

```sh
yen scan --game Game.exe --type i32 --value 100 --session player --limit 0 --json
# Take damage, then search for the health shown on screen.
yen refine --game Game.exe --session player --value 75 --json
```

Before editing, confirm that the last match tracks another change in health. A [live edit](skills/yen/references/sources.md) requires one match and the expected value. You can preview it with `--dry-run` and undo it with `restore` before refining again. **Refining replaces the restore point.**

Use only offline, single-player games you have permission to modify. [Back up your save first.](SECURITY.md)

### Did the value change again?

With one saved candidate, use one read-only call to watch for a difference
or wait for a specific condition. These examples require a build with the
commands listed by `doctor`.

```sh
yen watch --game Game.exe --session player --duration 5000 --json
yen wait --game Game.exe --session player --decreased --timeout 10000 --json
```

Read [the observation outcome](docs/json.md) before deciding what happened.
An authorized live edit can use `--verify-for 2000` to check two seconds of
samples after immediate verification. The original restore point stays intact.

## Build and run

**Experimental · 0.x.** Build on Linux with CMake 3.20+ and a 64-bit C17 compiler. Python 3.10+ enables the CLI tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Find the binaries in `build/` or `build/Release/`. The sandbox is optional. Native Linux and macOS builds work with files. For live games, use `yen.exe`.

<details>
<summary>Build yen.exe on Linux with MinGW-w64</summary>

```sh
cmake -S . -B build-win -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
```

</details>

## Install from a release

Open the [yen v0.3.1 release](https://github.com/jojo-shenanigans/yen/releases/tag/v0.3.1) to download the Windows x64 CLI and standalone skill.

Download both ZIPs and `yen-0.3.1-checksums.txt` into an empty directory. Verify the manifest and both archives before extracting them.

```sh
gh attestation verify yen-0.3.1-checksums.txt --repo jojo-shenanigans/yen --signer-workflow jojo-shenanigans/yen/.github/workflows/release.yml
sha256sum -c yen-0.3.1-checksums.txt
```

- **yen-0.3.1-windows-x64.zip** includes the CLI, docs and skill. Extract it and run `./yen.exe doctor --json` in Windows or `wine yen.exe doctor --json` in the game's prefix. Build from source for the sandbox.
- **yen-0.3.1-skill.zip** contains the standalone `yen/` folder. Use it in place of `skills/yen` below. The skill needs the CLI.

## Agents and scripts

Copy [`skills/yen`](skills/yen/SKILL.md) into a trusted project at `.agents/skills/yen` for [Codex](https://developers.openai.com/codex/skills/) or `.claude/skills/yen` for [Claude Code](https://code.claude.com/docs/en/skills).

For builds from this checkout, start with `yen doctor --no-path --json`. Use the matching packaged skill with older binaries. Check the [exit code](skills/yen/references/errors.md) and `ok` before reading the result. [JSON guide](docs/json.md) · [Schema](schemas/response.json)

## Contributing

Read the [contribution guide](CONTRIBUTING.md) and [architecture notes](docs/architecture.md). Include a reproducible test with your change. Keep game files, dumps, and sessions private.

[Jojo’s Shenanigans](https://jojo.dev.br/) · [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
