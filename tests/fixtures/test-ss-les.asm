cpu 8086
bits 16
org 0x100

    mov ds, [0x2c]          ; DS below SS, ES above it
    mov dx, cs
    mov ax, dx
    inc ax
    mov es, ax
    mov bx, pointer-8
    stc
    les di, [ss:bx+8]
    jnc failed
    cmp di, 0x45bc
    jne failed
    mov ax, es
    cmp ax, 0x0de0
    jne failed
    cmp bx, pointer-8
    jne failed
    mov bp, pointer+2
    les bp, [ss:bp-2]
    cmp bp, di
    jne failed
    mov ax, es
    cmp ax, 0x0de0
    jne failed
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
    dw 0x1111, 0x2222
    times 12 db 0
pointer dw 0x45bc, 0x0de0
    times 12 db 0
    dw 0x3333, 0x4444
message db 'SS LES OK', 13, 10, '$'
