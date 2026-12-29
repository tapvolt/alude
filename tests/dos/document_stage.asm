; Exercise staged save-as using only a private guest leaf and an alias.
cpu 8086
bits 16
org 100h
    mov dx,tmp
    mov ah,3ch
    xor cx,cx
    int 21h
    jc fail
    mov bx,ax
    mov dx,content
    mov cx,3
    mov ah,40h
    int 21h
    jc fail
    cmp ax,cx
    jne fail
    mov ah,45h
    int 21h
    jc fail
    mov si,ax
    mov ah,3eh
    int 21h
    jc fail
    mov dx,main
    mov ah,41h
    int 21h
    jnc fail
    mov bx,si
    mov ah,3eh
    int 21h
    jc fail
    mov dx,tmp
    mov di,main
    mov ah,56h
    int 21h
    jnc fail
    mov dx,main
    mov ah,41h
    int 21h
    jc fail
    mov dx,tmp
    mov di,outside
    mov ah,56h
    int 21h
    jnc fail
    mov di,main
    mov ah,56h
    int 21h
    jc fail
    mov ax,4300h
    int 21h
    jnc fail
    mov dx,main
    mov ax,4300h
    int 21h
    jc fail
    mov ax,4c00h
    int 21h
fail:
    mov ax,4c01h
    int 21h
main db 'C:',92,'edit.txt',0
tmp db 'edit.$$$',0
outside db '..',92,'EDIT.TXT',0
content db 'abc'
