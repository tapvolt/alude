cpu 8086
bits 16
org 0x100

    mov bp, sp
    mov cx, ds
    push ds
    mov ax, 0x3506
    int 0x21
    mov [saved], bx         ; offset first, then segment
    mov [saved + 2], es
    mov si, bx              ; independent copy in DI:SI
    mov di, es

    mov dx, 0x1234
    mov ax, 0x2506
    int 0x21
    mov ah, 0x35
    int 0x21
    cmp bx, 0x1234
    jne failed
    mov ax, es
    cmp ax, cx
    jne failed

    lds dx, [saved]
    cmp dx, si
    jne failed
    mov ax, ds
    cmp ax, di
    jne failed
    mov ax, 0x2506          ; copy unmapped DS:DX without dereferencing it
    int 0x21
    pop ds                  ; SS still addresses the original stack
    cmp sp, bp
    jne failed
    mov ax, ds
    cmp ax, cx
    jne failed

    mov ax, 0x3506
    int 0x21
    cmp bx, si
    jne failed
    mov ax, es
    cmp ax, di
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
        db 0
saved   dw 0, 0             ; odd address
message db 'LDS OK', 13, 10, '$'
