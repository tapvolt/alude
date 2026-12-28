# 0043 — Leave absent message-provider fallbacks intact

The [4.00](0040-dos-version-profile.md) profile can encounter a private
address query before a program reaches its directory logic. At Microsoft
MS-DOS revision `2d04cacc5322951f187bb17e017c12920ac8ebe2` the following source files distinguish
the caller, dispatcher and provider.

- [SYSMSG.INC lines 157–163](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/SYSMSG.INC#L157) defines AX=122Eh and the five even selectors. [MSGSERV.ASM lines 509–534 and 562–566](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/INC/MSGSERV.ASM#L509) seeds ES:DI with zero and stores the returned pairs.
- [MS_TABLE.ASM line 468](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MS_TABLE.ASM#L468) maps function 2Eh to MSG_RETRIEVAL. [MISC2.ASM lines 531–569](https://github.com/microsoft/MS-DOS/blob/2d04cacc5322951f187bb17e017c12920ac8ebe2/v4.0/src/DOS/MISC2.ASM#L531) distinguishes odd setters from even getters. Its getter loads ES:DI from a resident table.

ALUDE supplies no resident message tables. Preserve the caller's pair on
an absent-provider query, including a nonzero fallback. This is a synthetic
policy. A DOS provider could replace the pair. Fabricating a pointer would
expose unrelated bytes. A nondefault guest vector takes precedence, including
its ordinary stack and target faults. Leave setters, unrelated multiplex
calls and the default 3.30 profile outside this exception.

The first saved host diagnostic at `bab18a8` stopped at IP=1323h with
unsupported INT 2Fh, status 10 and empty stdout. The preceding bytes set
AX=122Eh and DL=0. This is evidence of the first stop only.
