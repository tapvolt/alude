cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov dx, cs
    mov si, ds
    mov ds, [0x2c]          ; DS now points one paragraph below SS
    xor cx, cx              ; no callee marker yet
    mov ax, callee
    push cs
    call ax
after_call:
    jnc failed
    jnz failed
    cmp cx, 1
    jne failed
    cmp sp, bx              ; RETF must have consumed both words
    jne failed
    mov ds, si
    ; COM starts at 0200h. Reach a distinct CS with the same linear image.
    call 0x0201:other_segment - 16
    cmp cx, 2
    jne failed
    cmp sp, bx
    jne failed

    mov cx, 0
    call far [pointer]
after_pointer:
    cmp cx, 2
    jne failed
    cmp sp, bx
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

callee:
    mov bp, sp
    cmp word [bp+0], after_call
    jne failed
    cmp [bp+2], dx
    jne failed
    mov cx, 1
    xor ax, ax              ; ZF set
    stc
    retf

failed:
    mov ax, 0x4c01
    int 0x21

other_segment:
    mov ax, cs
    cmp ax, 0x0201
    jne bad_segment
    mov cx, 2
    retf
bad_segment:
    mov ax, 0x4c01
    int 0x21

pointer dw other_segment - 16, 0x0201
message db 'RETF OK', 13, 10, '$'
