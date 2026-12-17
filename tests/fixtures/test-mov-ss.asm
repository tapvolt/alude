cpu 8086
bits 16
org 0x100

    mov di, ss
    mov bp, sp
    mov [saved], di
    mov dx, di
    dec dx                  ; one paragraph below the PSP
    mov bx, 0xa55a
    xor ax, ax              ; ZF set
    stc
    cli
    mov ss, dx
    mov sp, 0
    sti
    push bx                 ; 01FF:FFFE aliases 0200:FFEE
    jnc failed
    jnz failed
    mov ax, ss
    cmp ax, dx
    jne failed
    cmp sp, 0xfffe
    jne failed
    cmp [0xffee], bx        ; unchanged DS sees the marker
    jne failed
    cmp word [0xfffe], 0    ; not the entry return word
    jne failed
    pop ax
    cmp ax, bx
    jne failed
    test sp, sp
    jnz failed

    cli
    mov ss, [saved]
    mov sp, bp
    sti
    mov ax, ss
    cmp ax, di
    jne failed
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

saved dw 0
message db 'MOV SS OK', 13, 10, '$'
