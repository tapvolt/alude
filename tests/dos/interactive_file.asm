; Original 8086 one-line editor. Load EDIT.TXT, Left/Right, insert, Enter
; to save a new version, Escape returns 2. 78 bytes leaves cursor room.
cpu 8086
bits 16
org 100h
    mov ax,3
    int 10h
    mov dx,name
    mov ax,3d02h
    int 21h
    jc failure
    mov bx,ax
    mov dx,line
    mov cx,79
    mov ah,3fh
    int 21h
    jc failure
    cmp ax,78
    ja failure
    mov bp,ax
    xor di,di
    mov si,line
    mov cx,bp
    cld
print:
    jcxz position
    lodsb
    cmp al,32
    jb failure
    mov ah,0eh
    int 10h
    loop print
position:
    mov dx,di
    push bx
    xor bx,bx
    mov ah,2
    int 10h
    pop bx
    xor ah,ah
    int 16h
    cmp al,27
    je cancel
    cmp al,13
    je save
    or al,al
    jnz insert
    cmp ah,4dh
    jne left
    cmp di,bp
    jae position
    inc di
    jmp position
left:
    cmp ah,4bh
    jne position
    or di,di
    jz position
    dec di
    jmp position
insert:
    cmp al,32
    jb position
    cmp bp,78
    jae position
    mov cx,bp
    sub cx,di
    push di
    mov si,line-1
    add si,bp
    mov di,si
    inc di
    std
    rep movsb
    cld
    pop di
    mov [di+line],al
    inc bp
    inc di
    push di
    xor di,di
    push bx
    xor dx,dx
    xor bx,bx
    mov ah,2
    int 10h
    pop bx
    pop di
    mov si,line
    mov cx,bp
    jmp print
cancel:
    mov ax,4c02h
    int 21h
failure:
    mov ax,4c01h
    int 21h
save:
    xor cx,cx
    xor dx,dx
    mov ax,4200h
    int 21h
    jc failure
    mov dx,line
    mov cx,bp
    mov ah,40h
    int 21h
    jc failure
    cmp ax,bp
    jne failure
    mov ah,3eh
    int 21h
    jc failure
    mov ax,4c00h
    int 21h
name db 'EDIT.TXT',0
line times 79 db 0
