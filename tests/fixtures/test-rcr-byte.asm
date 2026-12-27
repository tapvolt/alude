cpu 8086
bits 16
org 100h

    mov ax, 005ah
    mov cx, 0
    cmp al, 59h
    rcr ah, 1
    jz fail
    jc fail
    jo fail
    cmp ax, 005ah
    jne fail
    mov bx, 8101h
    stc
    rcr bl, 1
    jnc fail
    jno fail
    jnz fail
    cmp bx, 8180h
    jne fail
    stc
    rcr bh, 1
    jnc fail
    jo fail
    cmp bx, 0c080h
    jne fail
    mov cx, 5580h
    clc
    rcr cl, 1
    jc fail
    jno fail
    cmp cx, 5540h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'RCR BYTE OK',13,10,'$'
