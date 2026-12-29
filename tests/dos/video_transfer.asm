cpu 8086
bits 16
org 100h
mov ax,3
int 10h
mov ax,0b800h
mov es,ax
mov di,81
mov si,worddata
mov cx,3
cld
rep movsb
mov ax,[es:di-3]
cmp ax,0da1ch
jne fail
mov ax,0b7ffh
mov es,ax
mov di,96
mov al,0c4h
mov cx,1
rep stosb
mov ax,0300h
xor bx,bx
int 10h
cmp dx,0
jne fail
mov dx,40
mov ah,2
int 10h
mov ah,8
int 10h
cmp ax,1cc4h
jne fail
ret
fail:
mov ax,4c01h
int 21h
worddata db 1ch,0dah,7
