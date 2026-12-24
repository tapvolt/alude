# SORT startup investigation

The [pinned executable](engines.md#freedos-sort--external-research-only)
reached its MZ entry on the Linux host. Independent FreeDOS results are pending.
The local Bochs installation, instrumented callback and FreeDOS boot media used
for FIND could not be located. No DOS output, exit status or PSP tail is inferred.

## Host diagnostics

Normal Makefile build, isolated HOME with equal MinRAM and MaxRAM, Landlock
read/execute allowlist and seccomp network denial. Probes confirmed denied
access to /etc/passwd and socket creation. File output capped at 64 KiB,
10 seconds per launch, 1,000,000 guest units. Checked executable SHA-256
before and after each invocation. Run from the private case directory as
`build/alude SORT.EXE < NAMES.IN > NAMES.OUT` using the absolute CLI path.
All three passes used the same four inputs at both sizes.

| Case | Exact stdin | 640 KiB | 73 KiB |
|---|---|---|---|
| NAMES | `Zulu\r\nAlpha\r\nMike\r\n` | 0 bytes / 10 | 0 bytes / 10 |
| DUPES | `Beta\r\nAlpha\r\nBeta\r\n` | 0 bytes / 10 | 0 bytes / 10 |
| EMPTY | zero bytes | 0 bytes / 10 | 0 bytes / 10 |
| LAST | `Zulu\r\nAlpha` | 0 bytes / 10 | 0 bytes / 10 |

PSP.COM returned 0 with hex `00 0D 31 00 A0` and `00 0D 31 40 12`
respectively (empty tail, first COM byte, PSP end). The stdin probe echoed
each input exactly with status 0. These are separate launch controls.

Each row above applies to each pass. The common stderr was
`ALUDE: unsupported opcode (IP=hhhh, value=xx)` followed by LF.

| Host pass | IP | Value | Decoded instruction |
|---|---|---|---|
| MZ loader | 0019 | F3 | F3 A5, REP MOVSW with DF set |
| After word copies | 001C | 2E | 2E 80 6C 12 10, SUB byte CS:[SI+12h],10h |
| After CS subtraction | 0024 | AF | SCASW |

Bare SCASW passed the synthetic CPU test after the last diagnostic.
Target regression tests use original programs. SORT comparisons on vamos
and both ROM profiles await a host match and independent captures.

## Follow-up after SCASW

Reverified the ZIP checksum and both SHA-256 digests. Used the same isolated
host controls, redirection and limits as above. Passes 1–3 used the normal
host build. Passes 4–15 compiled the same sources with an extra check at
CPU_UNSUPPORTED that read up to ten bytes via guest_read8 at CS:IP for
diagnostics. The additional check runs only on an unsupported instruction.
Normal host build SHA-256 at the final revision was
`a15f65ad5457159a06ee26e62a3b489bbf5e8221a1121c23f33874dfe0d7b92e`.

Every listed stop occurred for NAMES, DUPES, EMPTY and LAST individually.
Every output file existed with zero bytes. Every SORT process exited with
ALUDE status 10. The empty command tail, allocation end and binary echo
controls above passed each time.

At 73 KiB both the first and final normal builds stopped with
`ALUDE: invalid guest memory access (IP=0024, value=00)`. This is SCASW
after the backward word copy. The mapped end is 12400h. ES:FFFE with
ES=0350h requires bytes 134FEh and 134FFh. Keep the checked range intact.
A smaller reproducer sets ES=0350h and DI=FFFEh and executes AF with that map.

At 640 KiB the first fourteen stops used the unsupported opcode diagnostic
above. Pass 4 repeated pass 3 to capture the live unpacked operand.

| Pass | IP | Instruction or service |
|---|---|---|
| 1 | 002C | 16 PUSH SS |
| 2 | 0034 | CB RETF into relocated code |
| 3–4 | 0077 | 10 FF ADC BH,BH |
| 5 | 0027 | F6 D3 NOT BL |
| 6 | 003E | 83 D9 FE SBB CX,-2 |
| 7 | 0091 | 26 01 2D ADD ES:[DI],BP |
| 8 | 00AD | EA 00 00 10 02 JMP 0210:0000 |
| 9 | 19B5 | D2 E5 SHL CH,CL |
| 10 | 1711 | 26 89 57 02 MOV ES:[BX+2],DX |
| 11 | 0C0E | F7 E2 MUL DX |
| 12 | 0C18 | 26 C7 47 04 00 00 MOV word ES:[BX+4],0 |
| 13 | 27EB | 26 8A 25 MOV AH,ES:[DI] |
| 14 | 2817 | 26 C4 3D LES DI,ES:[DI] |
| 15 | 289D | ALUDE: unsupported INT 21h function (IP=289D, value=65) |

The final stop reports AH only. The bundled SOURCE/SORT/SORT.C enables
national language support by default and requests AX=6506h for a collation
table. Confirm AL and the call registers at the interrupt before choosing
a DOS response. A minimal service probe is MOV AX,6506h followed by INT 21h.
Keep the command argument-free. No DOS oracle or SORT target match yet.
