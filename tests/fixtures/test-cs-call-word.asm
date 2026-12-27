cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov ss, ax
    mov sp, 8001h
    mov bx, 12
    mov cx, 0
    jmp probe

times 4b04h-100h-($-$$) db 0
probe:
    call word [cs:bx+4c7ch]
resume:
    cmp cx, resume
    jne failed
    cmp sp, 8001h
    jne failed
    mov bp, slot
    call word [cs:bp]
after_bp:
    cmp cx, after_bp
    jne failed
    mov ax, cs
    mov ss, ax
    mov sp, 0fffeh
    mov ds, ax
    mov dx, message
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
message db 'CS CALL OK',13,10,'$'
times 4c88h-100h-($-$$) db 0
slot dw handler
    times 14 db 0
    dw failed
    times 14 db 0
    dw failed
times 4cd4h-100h-($-$$) db 0
handler:
    mov bp, sp
    mov cx, [bp]
    ret
