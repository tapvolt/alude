cpu 8086
bits 16
org 0x100

    mov bp, sample
    stc
    test word [sample], 0x0200
    jc failed
    jz failed
    js failed
    jo failed
    mov ds, [0x2c]          ; DS now sees the decoy below the SS word
    test word [bp], 0x8000
    jns failed
    jz failed
    cmp word [bp], 0x8201
    jne failed
    test word [sample], 0x0200
    jnz failed
    push cs
    pop ds
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
    dw 0
    times 14 db 0
sample dw 0x8201
message db 'WORD MASK OK', 13, 10, '$'
