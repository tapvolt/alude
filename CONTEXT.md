# ALUDE

**Guest**: The DOS application and its x86-visible state, not a copy of MS-DOS.

**Host**: The system running ALUDE, either an Amiga or a development machine.

**Guest interrupt vector**: The segment:offset pair associated with an interrupt number in one DOS program run. It is not a host address or a guarantee that the guest can call a handler there.

**Conventional memory size**: The guest address range measured from zero to the exclusive top of conventional memory. It includes any low addresses set aside for system use, even when they are unmapped.

**System reserve**: The free memory ALUDE aims to leave for AmigaOS after acquiring guest RAM. It is not part of the guest address space.

**Paragraph**: A 16-byte unit of DOS memory. A segment value names the paragraph where offset zero begins.

**DOS arena**: The contiguous range of whole mapped paragraphs that DOS accounts for as allocated, free or reserved. Mapped bytes outside the arena are not free space.

**Program block**: The contiguous paragraphs DOS assigns to a program starting at its Program Segment Prefix (PSP). Its size is not the length of the program file.

**Auxiliary allocation**: A block owned by a program in addition to its program block. Its first paragraph identifies the block, not its owner.

**COM segment**: The 64 KiB address window starting at a COM program’s PSP, initially shared by its code, data and stack. It is not a measure of how much memory DOS assigned to the program.

**DOS environment**: The guest variable list and accompanying program path supplied at launch. The guest path names the program to DOS code, not a host file or an accessible drive.

**Command tail**: The single line of argument bytes passed to a DOS program in its PSP, excluding the program name. It is not a list of separate arguments.
