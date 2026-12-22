# Report a fixed guest drive and root

The [FreeDOS reference](../research/find-reference.md#ordered-interrupt-census) queried the current drive twice and the default directory once before reading stdin. Report `C:\` to match the [guest program name](0011-dos-environment.md), not the host working directory. This is a reply, not a mount: there is no path lookup, mutable drive state, directory change or file access.

AH=19h returns zero-based drive 2. AH=47h accepts the default (DL=0) or explicit C: (DL=3); other selectors return DOS error 15 before checking the buffer. DOS omits the drive and leading backslash, so only the terminating NUL needs a checked write. Do not clear or require an entire 64-byte caller buffer. Use AX=`0100h` on success as a deterministic DOS compatibility convention, not a value established by the reference. See the [runtime contract](../architecture/runtime.md#current-drive-and-directory).
