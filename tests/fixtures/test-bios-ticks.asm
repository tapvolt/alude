cpu 8086
bits 16
org 0x100

    mov si, sp
    mov bx, 0x1234
    mov cx, 0xabcd
    mov dx, 0x5678
    xor ax, ax              ; set ZF
    mov al, 0xff
    stc
    int 0x1a
    jnc failed
    jnz failed
    test ax, ax             ; AH still zero, AL reports no rollover
    jnz failed
    cmp cx, 0x000c
    jne failed
    cmp dx, 0x0058
    jne failed
    mov [ticks_low], dx
    mov [ticks_high], cx

    mov cx, 0xffff
    mov dx, 0x4321
    mov ax, 0x0080
    test al, al             ; clear CF and ZF
    int 0x1a
    jc failed
    jz failed
    test ax, ax
    jnz failed
    cmp cx, 0x000c
    jne failed
    cmp dx, 0x0058
    jne failed
    cmp [ticks_low], dx
    jne failed
    cmp [ticks_high], cx
    jne failed
    cmp byte [ticks_low-1], '['
    jne failed
    cmp byte [ticks_low+2], ']'
    jne failed
    cmp byte [ticks_high-1], '<'
    jne failed
    cmp byte [ticks_high+2], '>'
    jne failed
    cmp bx, 0x1234
    jne failed
    cmp sp, si
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
           db '['
ticks_low  dw 0xaaaa
           db ']', '<'
ticks_high dw 0xbbbb
           db '>'
message db 'BIOS TICKS OK', 13, 10, '$'
