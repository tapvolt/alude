cpu 8086
bits 16
org 100h

    mov ax, 5a80h
    stc
    neg al
    jno fail
    jnc fail
    cmp ax, 5a80h
    jne fail
    mov ah, 1
    neg ah
    jnc fail
    jo fail
    cmp ax, 0ff80h
    jne fail
    mov bx, sample
    neg byte [bx]
    jnz fail
    jc fail
    neg byte [bx+1]
    jnc fail
    cmp word [bx], 100h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
sample db 0, 0ffh
msg db 'NEG BYTE OK',13,10,'$'
