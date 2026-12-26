cpu 8086
bits 16
org 0x100

    push ds
    mov ds, [0x2c]      ; One paragraph below ES and SS.
    mov ax, 0x5a77
    stc
    mov al, [decoy]
    pop ds
    jnc failed
    cmp ax, 0x5a81
    jne failed
    mov al, [decoy]
    cmp ax, 0x5a32
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db '['
source db 0x81
    times 15 db 0
decoy db 0x32
message db 'DS LOAD AL OK',13,10,'$'
