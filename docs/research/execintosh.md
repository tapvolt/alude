# Execintosh — application compatibility on AmigaOS

[Execintosh, revision `da3a458`](https://github.com/lainejones/Execintosh/tree/da3a45839ed391d5a831f31161f0054e8193bfe0) is a reference for **choosing and testing guest OS services**, not an x86 engine candidate. This note is based on upstream documentation, not an independent run. The ideas below are for later investigation, not changes to Phase 2H.

## What transfers to ALUDE?

Execintosh runs a Macintosh application's own 68k code on the Amiga CPU and handles Mac OS and Toolbox calls without a Mac ROM. ALUDE has a similar boundary at DOS software interrupts, but must also execute x86 instructions. Execintosh's application results tell us nothing about x86 interpreter speed on an A500.

The [upstream requirements](https://github.com/lainejones/Execintosh/blob/da3a45839ed391d5a831f31161f0054e8193bfe0/README.md#what-you-need) include a 68020 or better, AmigaOS 3.1+, reserved low memory and about 20 MB of free Fast RAM for a typical configuration. Keep ALUDE's 68000/Kickstart 1.3 baseline and [checked guest addresses](../architecture/guest-memory.md). Guest addresses must never become host pointers.

## First opportunity: a DOS call census

The [Warcraft trap census](https://github.com/lainejones/Execintosh/blob/da3a45839ed391d5a831f31161f0054e8193bfe0/docs/trap-census.md) found 454 distinct traps statically but observed 302 in one scripted session. An instrumented Basilisk II distinguished the application's 117.7 million calls from calls made by the ROM or System on its behalf. The difference matters: a static reference need not be on the tested path, and a single run cannot establish complete coverage.

When planning the independent DOS reference capture for [FreeDOS FIND](freedos-find.md), consider this approach after trust review:

1. Pin the binary, DOS environment, command tail and redirected input. Record exact output and exit status for the matching and no-match cases separately.
2. Record the application's ordered interrupt calls, including function selectors such as `INT 21h` AH and relevant results. Separate application startup and unpacking from DOS and BIOS internals. Count executed x86 instruction forms separately from service calls.
3. Compare the first divergence with ALUDE, not just the final error. Turn the smallest missing behaviour into an original NASM fixture. A rare startup call can block every run even if it never ranks highly by frequency.

Keep the capture external. The [static FIND investigation](freedos-find.md) is a prediction, not a reference run. Call counts indicate frequency, not time spent on an Amiga.

## Diagnostics, graphics and Win16

The [loader notes](https://github.com/lainejones/Execintosh/blob/da3a45839ed391d5a831f31161f0054e8193bfe0/docs/loader.md) describe several ideas worth revisiting:

- **Diagnostics:** Execintosh retains the last 48 traps and offers tracing, profiling, time limits and scripted input. Consider an optional fixed-size history of `CS:IP`, interrupt, function and result on failure. Keep diagnostics separate from guest stdout, retain the execution budget and reject unsupported calls explicitly rather than returning guessed success values.
- **Graphics:** Execintosh tracks changed rectangles, checks for framebuffer writes that bypass QuickDraw and converts changed chunky pixels to planar output. For future DOS video, compare that approach with marking writes through ALUDE's checked guest memory. Measure memory cost and conversion time on target before choosing a strategy.
- **Win16:** Upstream reports specific workflows in Word and Excel, including opening and saving documents. Use similarly concrete milestones when studying Windows imports: compare QuickDraw with GDI, window and event handling with USER, and memory and resource services with KERNEL. These are functional parallels, not compatible APIs.

## Reuse boundary

Upstream identifies the project as [GPL-3.0](https://github.com/lainejones/Execintosh/blob/da3a45839ed391d5a831f31161f0054e8193bfe0/LICENSE). No code, traces, tools or application assets were imported. Follow the [redistribution gate](engines.md#redistribution-gate) before considering reuse.
