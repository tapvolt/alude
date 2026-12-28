cpu 8086
bits 16
%ifdef MZ_IMAGE
    org 0
    db 'MZ'
    dw image_end, 1, 0, 2
    dw 32, 32, 8, 100h
    dw 0, 0, 0, 28, 0
    times 32-($-$$) db 0
%else
    org 100h
%endif

    mov si, ds              ; initial PSP in both formats
    mov ax, 1234h
    mov ds, ax
    mov es, ax
    mov bx, 0ffffh
    mov ax, 2fffh
    stc
    int 21h
    jnc failed
    cmp ax, 2fffh
    jne failed
    mov dx, ds
    cmp dx, 1234h
    jne failed
    mov dx, es
    cmp dx, si
    jne failed
    cmp bx, 80h
    jne failed
    mov cl, [es:bx]
    mov ch, 0
    add cx, 2               ; length byte and final CR
    mov ds, dx
    mov dx, bx
    mov bx, 1
    mov ah, 40h
    int 21h
    jc failed
    cmp ax, cx
    jne failed
    mov ax, 4c00h
    int 21h
failed:
    mov ax, 4c01h
    int 21h
image_end:
