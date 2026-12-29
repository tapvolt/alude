cpu 8086
bits 16
org 100h
    mov ah,30h
    int 21h
    cmp ax,1e03h
    je old
    cmp ax,4
    jne fail
    mov dl,'4'
    jmp print
old:
    mov dl,'3'
print:
    mov ah,02h
    int 21h
    mov ax,4c00h
    int 21h
fail:
    mov ax,4c01h
    int 21h
