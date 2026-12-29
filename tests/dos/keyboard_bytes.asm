cpu 8086
bits 16
org 100h
; BIOS peek and DOS console consume the same arrow, followed by 'Z'.
mov ah,1
int 16h
jz fail
cmp ax,4b00h
jne fail
mov ah,0bh
int 21h
cmp al,0ffh
jne fail
mov dl,0ffh
mov ah,6
int 21h
jz fail
cmp al,0
jne fail
mov ah,6
int 21h
jz fail
cmp al,4bh
jne fail
mov ah,8
int 21h
cmp al,'Z'
jne fail
mov ah,6
int 21h
jnz fail
ret
fail:
mov ax,4c01h
int 21h
