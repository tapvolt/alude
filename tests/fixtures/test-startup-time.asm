cpu 8086
bits 16
org 0x100

    mov si, sp
    cmp si, 0xfffe
    jne failed
    mov bp, sp
    cmp word [bp], 0
    jne failed
    mov bx, cs
    xor di, di              ; no callee marker yet
    push cs
    call word [slot]        ; near call adds only the return IP
after_call:
    cmp di, 1
    jne failed
    cmp sp, si
    jne failed

    mov cx, 0x1234
    mov dx, 0x5678
    mov ax, 0x00ff          ; AH=0, nonzero rollover input
    int 0x1a
    test ax, ax
    jnz failed
    cmp cx, 0x000c
    jne failed
    cmp dx, 0x0058
    jne failed
    jmp short save_ticks

callee:
    mov bp, sp
    cmp bp, 0xfffa
    jne failed
    cmp word [bp], after_call
    jne failed
    cmp [bp+2], bx
    jne failed
    cmp word [bp+4], 0
    jne failed
    mov di, 1
    retf

failed:
    mov ax, 0x4c01
    int 0x21

save_ticks:
    mov [ticks], dx
    mov [ticks+2], cx
    cmp byte [ticks-1], '<'
    jne failed
    cmp byte [ticks], 0x58
    jne failed
    cmp byte [ticks+1], 0
    jne failed
    cmp byte [ticks+2], 0x0c
    jne failed
    cmp byte [ticks+3], 0
    jne failed
    cmp byte [ticks+4], '>'
    jne failed
    cmp byte [slot-1], '['
    jne failed
    cmp word [slot], callee
    jne failed
    cmp byte [slot+2], ']'
    jne failed

    ; ALUDE intercepts INT without pushing over the consumed RETF frame.
    cmp word [bp], after_call
    jne failed
    cmp [bp+2], bx
    jne failed
    cmp word [bp+4], 0
    jne failed
    cmp di, 1
    jne failed
    cmp sp, si
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

align 2, db 0
      db '['
slot  dw callee
      db ']', '<'
ticks dw 0xaaaa, 0xbbbb
      db '>'
message db 'STARTUP TIME OK', 13, 10, '$'
