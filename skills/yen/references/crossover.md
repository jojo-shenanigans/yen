# Launcher setup

Select the owner's existing x64 bottle containing the authorized application. Locate the installed CrossOver bundle and set CX_WINE to its Contents/SharedSupport/CrossOver/bin/wine. Set BOTTLE to the exact name and EXE to the absolute host path of yen.exe. Use separate arguments, for example `"$CX_WINE" --bottle "$BOTTLE" "$EXE" doctor --no-path --json`. Require platform windows, arch x86_64 and runtime availability. Use explicit Windows paths for inputs and a private session --dir. Recheck after changing the launcher, executable, prefix or bottle. Identify the target again inside that bottle. A diagnostic does not validate a PID. Avoid assuming drive mappings. On Wine use the same WINEPREFIX and winepath -w for absolute host data paths. Keep stderr separate from stdout. If the bottle is missing or the launcher fails before JSON, verify its installation, name and architecture. Never silently fall back to a default bottle.

For restricted bottles, use a private working directory inside the bottle's
`drive_c/Tools/yen/` tree. Pass its host path as the subprocess working
directory. Avoid the launcher's `--workdir` option with custom loaders that
handle it differently. Verify the effective directory with a local
`doctor --json` before creating sessions. Keep the returned path private.
If the directory differs, stop and check mappings without adding host drives.

## Persistent client

Use the packaged [Python client](../scripts/yen_client.py) for repeated
`scan`, `refine` and `matches` calls with a trusted persistent build.
Python 3.10+ needs no extra packages. Run the sequence in one Python process.
Pass the skill directory, trusted absolute launcher and executable paths,
bottle name, private working directory and independently verified PID.
For example, inside an async function after importing `runpy` and `Path`:

```python
workflow = runpy.run_path(str(Path(skill) / "scripts/yen_client.py"))["workflow"]
argv = [launcher, "--bottle", bottle, exe]
async with workflow(argv, directory, "1.5.0") as request:
    target = ["--game", game, "--pid", str(pid), "--session", session]
    scan = await request("scan", "--type", "i32", "--value", observed, *target)
    count = scan["result"]["total_matches"]
```

Keep follow-up requests inside the block. Pass strings as separate arguments.
Check the returned PID and match count before proceeding. Refine only after
a new observation. Close the block before changing target or setup. For a
known older transport use `persistent=False` with a compatible version.
Never switch modes to retry an error. The client checks doctor, stops on bad
responses and times out after 60 seconds per request by default. On timeout,
inspect saved state before starting a new workflow. Use the normal authorization
and verification procedure separately for edits.
