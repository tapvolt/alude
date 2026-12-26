cpu 8086
bits 16
org 0x100

    mov es, [es:0x2c]          ; environment segment from the PSP, DS unchanged
    cld
    mov cx, 0
    mov si, 4
    mov ax, 0x5a00
    es lodsb                ; 'C' at the start of the guest path
    cmp ax, 0x5a43
    jne failed
    cmp si, 5
    jne failed
    lodsb                   ; PSP:0005 is zero, not the ':' at ES:0005
    cmp ax, 0x5a00
    jne failed
    cmp si, 6
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db 'ES LODSB OK', 13, 10, '$'
