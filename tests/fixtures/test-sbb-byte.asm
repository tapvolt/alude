cpu 8086
bits 16
org 100h

    mov ax, 5a01h
    neg al
    db 1ah, 0c0h         ; SBB AL,AL in register-destination direction
    jnc fail
    jo fail
    cmp ax, 5affh
    jne fail
    mov ax, 807fh
    stc
    db 1ah, 0e0h         ; SBB AH,AL
    jno fail
    jc fail
    cmp ax, 007fh
    jne fail
    mov al, 0
    mov bx, sample
    stc
    sbb al, [bx]
    jnc fail
    jnz fail
    cmp byte [bx], 0ffh
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
sample db 0ffh
msg db 'SBB BYTE OK',13,10,'$'
