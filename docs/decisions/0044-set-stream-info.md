# 0044 — Accept a redirected file information request without a device

At `15cd4dd` the saved host case returned 10 with empty stdout at
`13D2h`, INT 21h/AH=44h. Static bytes show a query of handle 0 followed
by setting bit zero in DH and requesting AX=4401h. The CLI diagnostic
identifies AH only. No external invocation was used to test this decision.

Microsoft MS-DOS 4.00 [MSGSERV.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/MSGSERV.ASM#L387) pairs
the query with setting or clearing the critical-error bit. Its
[IOCTL.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/IOCTL.ASM#L255) resolves the handle before checking
the high byte. It permits DH=0 or 1 and skips the DL store for a file.
The kernel ORs DH into the high flags byte. Its file query at lines
292–304 omits that byte. The old low flags are in AL. The
[return path](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_CODE.ASM#L294) clears saved carry and writes
AX to the caller. The saved-register lookup in
[DISP.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/DISP.ASM#L545) uses SI and DS.

Use the [synthetic information word](0032-stream-info.md) on both profiles.
Accept the two valid high bytes without storing a mode. ALUDE has no
critical-error delivery on these streams. Return AX=4400h because the
previous low information byte is zero. Preserve DX even on errors.
Invalid handle takes precedence over invalid data. Returning success
neither enables character-device features nor changes a host descriptor.
Revisit shared state if a future service observes critical-error policy.
