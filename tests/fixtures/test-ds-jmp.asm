cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, pointer-10h-68h
    mov si, sp
    stc
    jmp word [ds:bp+68h]
fail:
    mov ax, 4c01h
    int 21h
odd_target:
    jnc fail
    cmp sp, si
    jne fail
    cmp word [bp+68h], fail
    jne fail
    cmp word [es:bp+68h], fail
    jne fail
    jmp word [ds:pointer+2-10h]
    jmp fail
done:
    cmp sp, si
    jne fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
msg db 'DS JMP OK',13,10,'$'
align 2
    db 0
    dw fail
    times 14 db 0
pointer dw odd_target, done
    times 12 db 0
    dw fail
