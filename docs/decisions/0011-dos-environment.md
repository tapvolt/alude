# Give the DOS environment one paragraph below the PSP

**Accepted and implemented in Phase 2J, step 4.** The [DOS 3.30 reply](0010-dos-version.md) selects a [startup path](../research/freedos-find.md#turbo-c-before-and-after-main) that expects an environment and program name. At 72 KiB the entire range from the PSP to the conventional limit is the COM segment. Even its zero-filled bytes are usable by the program.

Map `[01FF0h,02000h)` in the same allocation as the program. Account for it as one `DOS_AUXILIARY` paragraph owned by PSP `0200h`, followed by the unchanged program block. Both live for one run. This uses two of eight records but gives the environment an explicit owner without a second lifetime rule for mapped bytes outside the arena. No guest MCB or new DOS operation is implied.

- [0008](0008-guest-memory.md): retain one checked map and separate block accounting. Back a low paragraph explicitly; the arena and mapping now start before the program, not at it. The interpreter still checks mapping, not ownership.
- [0009](0009-configurable-conventional-ram.md): replace the fully unmapped 8 KiB prefix with 8,176 unmapped bytes. Keep conventional totals, PSP, program sizes and fallback order. **Every host allocation attempt needs 16 more contiguous bytes**, including at the minimum. A formerly exact fit may now fall back to a smaller total, change memory class or fail. Never reduce the reserve or silently omit the environment. See [sizes and launch checks](../architecture/conventional-ram.md#from-a-successful-allocation-to-a-dos-program).

## Guest bytes

Use one fixed uppercase DOS path `C:\APP.COM` for every image. The environment at `01FF:0000` is exactly:

```text
00 00  01 00  43 3A 5C 41 50 50 2E 43 4F 4D  00  00
empty  count  C  :  \  A  P  P  .  C  O  M   NUL pad
```

The double NUL ends the empty variable list. The little-endian word counts one following string. Its ten ASCII bytes start at `0004h`; terminate at `000Eh` and zero the spare byte. Use a fixed literal with a build-time fit check (at most 11 path bytes plus NUL), not a truncating copy. No caller supplies a name, so even a long or non-DOS host filename cannot change or invalidate the guest bytes. Rebuild them on every successful launch before publishing `FF 01` at PSP:002Ch.

A program inspecting its own name will see the alias, not the actual filename. Deriving a basename would expose host data and require encoding, invalid-character and collision rules. No host variables, directory queries or drive mappings are involved. The string grants no file access.

## Alternatives

Placing the environment above the window fails at the minimum. Raising the minimum, shrinking the window or changing the PSP would break existing launch guarantees. A separate allocation would complicate checked aliases and cleanup without saving bytes. Two paragraphs would allow longer names, but the fixed alias fits in one. Revisit the layout before supporting variable environments or visible MCBs; there is no spare header paragraph immediately before the PSP.
