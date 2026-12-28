bits 16
cpu 8086
org 100h

; A caller uses OR AL,AL to distinguish absence from installation.
mov ax, 352fh
int 21h
push es
push bx
cmp bx, 2fh
jne bad
mov ax, es
cmp ax, 0f000h
jne bad
mov bx, 0abcdh
mov cx, 1234h
mov dx, 0ff09h
mov di, 0ffffh
mov es, di
mov ax, 0b700h
stc
std
pushf
pop si
int 2fh
pushf
pop bp
cld
cmp si, bp
jne bad
or al, al
jnz bad
cmp ax, 0b700h
jne bad
cmp bx, 0abcdh
jne bad
cmp cx, 1234h
jne bad
cmp dx, 0ff09h
jne bad
mov ax, es
cmp ax, di
jne bad
cmp di, 0ffffh
jne bad

call disable
; An actual guest handler wins, and restoring the saved pair removes it.
mov dx, handler
mov ax, 252fh
int 21h
mov ax, 0b700h
int 2fh
cmp al, 0ffh
jne bad
mov ax, 0b707h
xor bx, bx
int 2fh
cmp ax, 0b7ffh
jne bad
pop dx
pop ds
mov ax, 252fh
int 21h
push cs
pop ds
mov ax, 0b700h
clc
int 2fh
jc bad
or al, al
jnz bad
call disable
mov dx, msg
mov ah, 9
int 21h
mov ax, 4c00h
int 21h
bad:
mov ax, 4c01h
int 21h
; Disable before and after guest ownership. Compare the full flags image.
disable:
mov ax, 0b707h
xor bx, bx
stc
pushf
pop si
int 2fh
pushf
pop bp
cmp si, bp
jne bad
cmp ax, 0b707h
jne bad
or bx, bx
jnz bad
ret
handler:
mov al, 0ffh
iret
msg db 'APPEND ABSENT OFF',13,10,'$'
