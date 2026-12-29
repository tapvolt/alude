# 0049 — Report no resident IFSFUNC provider under DOS 4.00

The saved 9b056eb missing-directory capture stopped at IP=149Fh on
INT 2Fh, status 10, after 33 stdout bytes. Its receipt manifest begins
22660318. Static code at 149Ch loads AX=0500h. The following comparison
tests AL against FFh. This identifies an installation test from the code.
The saved diagnostic gives neither a live AX snapshot nor a later call.

At Microsoft MS-DOS revision `2d04cacc5322951f187bb17e017c12920ac8ebe2`,
[SYSMSG.INC 144–146](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/SYSMSG.INC#L144)
distinguishes installation (0500h) from fetching extended error text
(0502h). [MSGSERV.ASM 983–991](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/MSGSERV.ASM#L983)
checks for FFh before requesting the text. The pinned source files have
SHA-256 prefixes 75f9f86c and 1d107cad respectively.

Use the supplied zero AL for absence on the DOS 4.00 default vector only.
Preserve the entire caller state except the normal IP and budget advance.
Only the profile, exact vector pair and AX select this reply. Guest-owned
vectors still receive the original call. No resident service is installed.
The default 3.30 policy, extended error text calls, DOS handle routing and
host streams retain their existing behavior. A later successful exit would
require separate evidence of diagnostic delivery.
