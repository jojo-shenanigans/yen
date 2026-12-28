# Reproducible workflow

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
