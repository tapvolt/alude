cpu 8086
bits 16
org 0x100

; Shift right from the end so each source byte survives until read.
    mov si, backward + 4
    mov di, backward + 5
    mov cx, 5
    std
    rep movsb
    cld

; The same overlap going forward must propagate the first byte.
    mov si, forward
    mov di, forward + 1
    mov cx, 5
    rep movsb

    mov bx, 1
    mov dx, backward
    mov cx, output_end - backward
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    mov ax, 0x4c01
    int 0x21

backward: db 'ABCDE_', 13, 10
forward:  db 'A_____', 13, 10
output_end:
