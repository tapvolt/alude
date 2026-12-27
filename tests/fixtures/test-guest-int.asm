cpu 8086
bits 16
org 100h

    mov dx, outer
    mov ax, 2560h
    int 21h
    mov dx, inner
    mov ax, 2561h
    int 21h
    mov bx, sp
    mov cx, 0
    sti
    stc
    int 60h
resume:
    jnc fail
    cmp cx, 2
    jne fail
    cmp sp, bx
    jne fail
    pushf
    pop ax
    test ax, 200h
    jz fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
outer:
    mov bp, sp
    cmp word [bp], resume
    jne fail
    inc cx
    int 61h
    iret
inner:
    pushf
    pop ax
    test ax, 200h
    jnz fail
    inc cx
    iret
fail:
    mov ax, 4c01h
    int 21h
msg db 'GUEST INT OK',13,10,'$'
