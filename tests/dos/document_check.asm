cpu 8086
bits 16
org 100h
    mov dx, traversal
    mov ax,4300h
    int 21h
    jnc fail
    cmp ax,2
    jne fail
    mov ax,3d00h
    int 21h
    jnc fail
    cmp ax,2
    jne fail
    mov dx,volume
    mov ax,3d00h
    int 21h
    jnc fail
    mov dx,bad
    mov ax,3d00h
    int 21h
    jnc fail
    mov dx,leaf
    mov ax,4300h
    int 21h
    jc fail
    cmp cx,1
    jne fail
    mov ax,4301h
    int 21h
    jnc fail
    cmp ax,1
    jne fail
    mov ax,3d00h
    int 21h
    jc fail
    mov bx,ax
    mov ah,45h
    int 21h
    jc fail
    mov di,ax
    mov dx,0ffffh
    mov cx,dx
    mov ax,4202h
    int 21h
    jc fail
    cmp ax,1
    jne fail
    mov ah,3eh
    int 21h
    jc fail
    mov bx,di
    mov dx,buf
    mov cx,4
    mov ah,3fh
    int 21h
    jc fail
    cmp ax,1
    jne fail
    mov al,[buf]
    cmp al,'b'
    jne fail
    mov ah,40h
    int 21h
    jnc fail
    cmp ax,5
    jne fail
    mov ah,3eh
    int 21h
    jc fail
    ret
fail:
    mov ax,4c01h
    int 21h
traversal db '..',92,'EDIT.TXT',0
volume db 'S:EDIT.TXT',0
bad db 'D:',92,'EDIT.TXT',0
leaf db 'c:',92,'edit.txt',0
buf times 4 db 0
