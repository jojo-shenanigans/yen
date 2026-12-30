[![yen by Jojo’s Shenanigans](docs/banner.png)](https://jojo.dev.br/)

**yen** is a command-line memory editor for offline, single-player games. Find a number by watching how it changes in the game.

[Download yen for Windows x64](https://github.com/jojo-shenanigans/yen/releases/latest) · [Wine and CrossOver](docs/compatibility.md) · [Command reference](skills/yen/references/commands.md)

<details>
<summary>Verify and install a release</summary>

Download both ZIPs and the checksum file from the same release into an empty directory. On Linux with GitHub CLI, replace the example version with the one you downloaded.

```sh
version=1.5.0
gh attestation verify "yen-$version-checksums.txt" --repo jojo-shenanigans/yen --signer-workflow jojo-shenanigans/yen/.github/workflows/release.yml &&
  sha256sum -c "yen-$version-checksums.txt"
```

Continue only if both checks pass. Extract the Windows ZIP and run `./yen.exe doctor --json` on Windows or `wine yen.exe doctor --json` in the game's prefix. The Windows ZIP includes the skill. The standalone skill ZIP still needs the CLI.

</details>

## Find your health

Coming from [Cheat Engine or Bit Slicer](skills/yen/references/workflows.md)? Start `yen.exe --interactive` in a private folder. On Wine or CrossOver, use the game's prefix or bottle.

[Back up your save](SECURITY.md) and use only games you have permission to modify. Replace `Game.exe` with your game's executable name.

At **100** health, type this in the console.

```text
first-scan --game Game.exe --type 4bytes --value 100 --session hp --limit 0
```

Take a hit. If you have **75** health left, enter the new number. If you only know it went down, enter `decreased` instead.

```text
75
```

Repeat until one candidate remains. The prompt shows the last saved value.

```text
yen[hp | Game.exe | PID 1234 | 1 candidate | 0x1234abcd = 75]>
```

Use `undo` to recover from a bad filter, `status` for a summary or `help` for more commands. In supported terminals, **↑/↓** recall commands and **Tab** completes them.

Confirm a single match follows another health change before [previewing an edit](skills/yen/references/sources.md) outside the console. **Refining replaces the restore point.** Restarting the game requires a new search.

<details>
<summary>Try it without a game on Linux or macOS</summary>

Build from source, put both binaries on your PATH and run these commands in an empty private folder.

```sh
yen-sandbox
yen scan --input initial.bin --type i32 --value 100 --session hp
yen refine --input damaged.bin --session hp --decreased
```

Two values start at 100. Only the one at `0x100` drops to 75. [Try checkpoints and editing a copy](skills/yen/references/workflows.md).

</details>

## Build from source

<details>
<summary>Build, test and cross-compile</summary>

Build on Linux with CMake 3.20+ and a 64-bit C17 compiler. Python 3.10+ enables the CLI tests.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Find the binaries in `build/` or `build/Release/`. The sandbox is optional. Native Linux and macOS builds work with files. For live games, use `yen.exe`.

**Build yen.exe on Linux with MinGW-w64**

```sh
cmake -S . -B build-win -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build-win --parallel
```

</details>

## Agents and scripts

Copy [`skills/yen`](skills/yen/SKILL.md) into a trusted project at `.agents/skills/yen` for [Codex](https://developers.openai.com/codex/skills/) or `.claude/skills/yen` for [Claude Code](https://code.claude.com/docs/en/skills).

For builds from this checkout, start with `yen doctor --no-path --json`. Use the matching packaged skill with older binaries. Check the [exit code](skills/yen/references/errors.md) and `ok` before reading the result. [JSON guide](docs/json.md) · [Schema](schemas/response.json)

For repeated calls, see the [persistent pipe protocol](docs/json.md). The [command reference](skills/yen/references/commands.md) covers observation and calculated balances. See [evaluation limits](docs/performance.md).

## Contributing

Read the [contribution guide](CONTRIBUTING.md) and [architecture notes](docs/architecture.md). Include a reproducible test with your change. Keep game files, dumps, and sessions private.

[Jojo’s Shenanigans](https://jojo.dev.br/) · [MIT license](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
