cpu 8086
bits 16
org 100h
    mov dx, name
    mov ax, 4300h
    int 21h
    jc failed
    or cx, cx
    jnz failed
    xor cx, cx
    mov ah, 3ch
    int 21h
    jc failed
    mov bx, ax
    mov dx, msg
    mov cx, 2
    mov ah, 40h
    int 21h
    jc failed
    mov cx, bx
    mov bx, 1
    mov ah, 46h
    int 21h
    jc failed
    mov ax, 4c00h
    int 21h
failed:
    mov ax, 4c01h
    int 21h
name db 'EDIT.TXT',0
msg db 'OK'
