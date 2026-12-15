# Build one DOS command tail from host arguments

Use the strings delivered to `main`, prefixing each guest argument with one space, rather than parsing a platform-specific raw command line or inventing DOS quoting. This preserves bytes within an argument but loses argument boundaries, including the distinction between `"a b"` and `a b`. Reject CR/LF and tails over 126 bytes rather than passing an ambiguous or truncated line: the final CR must fit in the PSP, even when the first instruction starts at `0100h`.
