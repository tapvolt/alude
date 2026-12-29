cpu 8086
bits 16
org 100h
mov ax,3
int 10h
mov ax,0b800h
mov es,ax
xor di,di
mov cx,2000
mov ax,1e41h
cld
rep stosw
mov bx,0
mov ah,8
int 10h
cmp ax,1e41h
jne bad
mov ax,09c4h
mov bl,2fh
mov cx,80
int 10h
mov bx,158
mov ax,[es:bx]
cmp ax,2fc4h
jne bad
mov ax,0b7ffh
mov ds,ax
mov si,16
mov di,160
mov cx,80
rep movsw
mov ax,[es:318]
cmp ax,2fc4h
jne bad
mov di,319
mov al,0eh
stosb
mov si,334
mov di,320
movsb
mov ax,[es:319]
cmp ax,0c40eh
jne bad
ret
bad:
mov ax,4c01h
int 21h
