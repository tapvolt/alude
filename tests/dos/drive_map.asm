cpu 8086
bits 16
org 100h

; The default root has one file, an empty directory and a second file.
; Keep a DTA alive across a drive and directory change.
    mov ah,19h
    int 21h
    cmp al,2
    jne bad
    mov dx,all
    mov cx,10h
    mov ah,4eh
    int 21h
    jc bad
    cmp byte [9eh],'A'
    jne bad
    cmp word [9ah],3
    jne bad
    mov dx,child
    mov ah,3bh
    int 21h
    jc bad
    mov dl,3
    mov ah,0eh
    int 21h
    mov ah,19h
    int 21h
    cmp al,3
    jne bad
    mov si,buffer
    mov dl,3
    mov ah,47h
    int 21h
    jc bad
    cmp word [buffer],'BO'
    jne bad
    mov ah,4fh
    int 21h
    jc bad
    test byte [95h],10h
    jz bad
    cmp byte [9eh],'B'
    jne bad
    mov dx,empty
    mov ah,4eh
    int 21h
    jnc bad
    cmp ax,18
    jne bad
    mov dx,escape
    mov ah,3bh
    int 21h
    jnc bad
    cmp ax,3
    jne bad
    mov dx,other
    mov ah,4eh
    int 21h
    jc bad
    cmp byte [9eh],'Z'
    jne bad
    mov dx,absent
    mov ah,4eh
    int 21h
    jnc bad
    cmp ax,21
    jne bad
    mov ax,4c00h
    int 21h
bad:
    mov ax,4c01h
    int 21h
all db '*.*',0
child db 'box',0
empty db 'C:*.*',0
escape db 'C:\..',0
other db 'D:\*.*',0
absent db 'A:\*.*',0
buffer times 64 db 0
