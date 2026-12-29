cpu 8086
bits 16
org 100h
mov ax,0003h
int 10h
mov ax,0100h
mov cx,2007h
int 10h
mov ax,1003h
xor bx,bx
int 10h
mov ax,0b800h
mov es,ax
xor di,di
mov si,heading
mov ah,1fh
cld
banner:
lodsb
or al,al
jz rows
stosw
jmp banner
rows:
mov di,160
mov cx,256
xor ah,ah
next:
mov al,0dbh
stosw
mov al,'A'
stosw
mov al,0c4h
stosw
mov al,0b3h
stosw
mov al,' '
stosw
inc ah
test ah,15
jnz cont
add di,160
cont:
loop next
mov ax,4c00h
int 21h
heading db 'ALUDE  CP437     80 x 25    16 ink / paper combinations per row',0
