# 0047 — Keep the last DOS error within one guest run

The saved 3f2e482 case wrote 30 bytes then stopped with status 10 at
0801h on AH=59h. Static code at 07FCh sets BX to zero before the call.
That stop alone does not identify the last error. Return the error actually
reported by the run, even when there is no catalog.

At Microsoft MS-DOS revision `2d04cacc5322951f187bb17e017c12920ac8ebe2`,
[GETSET.ASM lines 784–807](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/GETSET.ASM#L784)
places the code in AX, class in BH, action in BL and locus in CH.
[MS_CODE.ASM line 297](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_CODE.ASM#L297)
clears saved carry on this successful return.
[MS_TABLE.ASM lines 140–172](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_TABLE.ASM#L140)
assigns no more files to NotFnd/User/Disk. The
[constants](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/ERROR.INC#L125)
give 8, 3 and 2 respectively. The
[lookup](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_CODE.ASM#L365)
retains the service locus for FFh. Use the
[dispatcher default](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/DISP.ASM#L360)
of unknown for invalid function. The input adapter's seek failure uses
the [seek classification](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_TABLE.ASM#L192)
as a policy choice without simulating a critical error handler.

Save one word per invocation and derive the metadata at query time. Both
profiles use the same [bounded mapping](../architecture/runtime.md#extended-error-query).
Keep the most recent AX failure through successes and repeat queries.
This deterministic lifetime is local policy. No device record is modeled,
so leave the caller's ES:DI intact. Never copy host addresses or errno.
