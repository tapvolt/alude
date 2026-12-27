cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; source one paragraph below CS
    mov dx, cs
    inc dx
    mov ds, dx              ; DS one paragraph above SS
    mov si, decoy
    mov ax, 0x5a7f
    stc
    add al, [es:si]
    jc failed
    jno failed
    jns failed
    cmp ax, 0x5a80
    jne failed
    mov bp, decoy+4
    mov bx, 0xff34
    stc
    add bh, [es:bp-4]
    jnc failed
    jnz failed
    jo failed
    cmp bx, 0x0034
    jne failed
    cmp byte [es:si], 1
    jne failed
    cmp byte [bp-4], 0x20
    jne failed
    cmp byte [si], 0x40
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
    db 1
    times 15 db 0
decoy db 0x20
    times 15 db 0
    db 0x40
message db 'ES BYTE ADD OK', 13, 10, '$'
