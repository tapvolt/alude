cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    mov di, sample
    mov dx, 0180h
    stc
    cmp [cs:di], dh
    jc fail
    jno fail
    js fail
    cmp dx, 0180h
    jne fail
    mov bp, sample + 1
    cmp [cs:bp-1], dl
    jne fail
    cmp dh, [cs:di]
    jnc fail
    jns fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
msg db 'CS CMP BYTE OK',13,10,'$'
align 2
db 0
sample db 80h
times 15 db 0
db 1
