# 0048 — A stable empty lead-byte list in the DOS 4.00 profile

The saved 684d7a6 production stop at 08CCh followed a lead-byte query.
The separately reviewed diagnostic recorded ten AX=6300h returns. At 08C1h
the last returned AX=63FFh, CF set and DS:SI=0000:0000. At 08CCh the same
address failed the checked word read. The map began at 1FF0h. This evidence
identifies the source operand without predicting subsequent execution.

At Microsoft MS-DOS revision `2d04cacc5322951f187bb17e017c12920ac8ebe2`,
[GETSET.ASM](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/GETSET.ASM#L857)
returns the data pointer after the length in both the configurable and
fixed branches (lines 857–872 and 899–905). The
[country table layout](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/DOSCNTRY.INC#L80)
places a word length before the data. ALUDE supplies only the terminating
zero pair for single-byte text. The address and reduced extent are local
policy. There is no exposed length, additional ranges or code page switch.

Keep [decision 0031](0031-dbcs.md) for 3.30. Under 4.00 a two-byte data
view below the environment survives resize and release of DOS blocks.
A PSP field could be overwritten by a DTA or guest store. The environment
can be freed. A dedicated allocated block would change memory accounting.
The view consumes no paragraphs and grants no writable or executable RAM.
A conflicting map disables the entire synthetic pair. This also means
callers requiring a DOS transfer buffer cannot use this address.
