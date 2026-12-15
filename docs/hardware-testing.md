# Testing on a physical Amiga

The most useful result is a run of the current build on a real A500. The [roadmap](../ROADMAP.md) records an earlier Phase 1C hardware report. The more recent Kickstart tests used [FS-UAE](testing.md#kickstart-13-in-fs-uae), not physical hardware.

## Prepare the machine

1. [Build the Amiga executable](building.md#amiga-cross-build). Transfer `ALUDE` and the eleven `.COM` files from `build/amiga/` to an Amiga disk or accessible directory.
2. Note the model, CPU, accelerator (including ACA500+ if fitted), Kickstart version, Chip, slow and Fast RAM, and whether you booted into the CLI or Workbench. Note any `S:ALUDE.cfg` overrides. No settings file is required.
3. Open the Amiga Shell. Substitute the actual drive or path for `DF1:` in both places in each command.

## Run the examples

Start with the greeting, then check the two ways of writing the arguments. Each should print one line with CRLF and return to the prompt.

```text
DF1:ALUDE DF1:HELLO.COM
Hello from ALUDE

DF1:ALUDE DF1:ARGS.COM alpha beta
alpha beta

DF1:ALUDE DF1:WRITE.COM alpha beta
alpha beta
```

Run the remaining examples in order. Some deliberately omit the final newline, so the next prompt may appear on the same line.

| Command | Expected result |
| --- | --- |
| `DF1:ALUDE DF1:RET.COM` | Silent return to the Shell |
| `DF1:ALUDE DF1:COUNT.COM` | `123456789` |
| `DF1:ALUDE DF1:ALPHABET.COM` | `ABCDEFGHIJKLMNOPQRSTUVWXYZ` |
| `DF1:ALUDE DF1:SUM.COM` | `55` |
| `DF1:ALUDE DF1:CALL.COM` | `Subroutine test passed` |
| `DF1:ALUDE DF1:FLAGS.COM` | `CPU flag tests passed` |
| `DF1:ALUDE DF1:TRIM.COM` | `Left trimmed` |
| `DF1:ALUDE DF1:LOOP.COM` | Execution budget diagnostic, status 10 and return to the Shell |

Run `LOOP.COM` last. It deliberately loops forever in guest code to test whether ALUDE stops it. The diagnostic is expected for this program only.

## Report the results

Please include the build revision if known, the machine details above, each command, its actual output and whether the Shell prompt returned. For failures, include the full diagnostic and any steps needed to reproduce it. Partial runs are useful too, especially `ARGS.COM` and `WRITE.COM` on a physical A500. Do not attach ROMs, toolchain archives or commercial applications.
