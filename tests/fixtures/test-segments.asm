cpu 8086
bits 16
org 0x100

    mov dx, cs              ; 8C CA at the COM entry point
    mov bx, 0x301           ; odd word destinations in zero-filled RAM
    mov [bx], dx
    mov [bx+2], ds
    mov [bx+4], es
    mov [bx+6], ss
    mov dx, [2]             ; exclusive end of the program block from the PSP
    mov [bx+8], dx
    mov dx, [0x2c]          ; environment segment, not a dereference
    mov [bx+10], dx

    mov dx, bx
    mov bx, 1
    mov cx, 12
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    mov ax, 0x4c01
    int 0x21
