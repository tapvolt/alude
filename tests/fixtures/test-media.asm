bits 16
cpu 8086
org 100h

; DOS selects with zero-based DL and reports the actual drive through 19h.
mov dx, logs
mov ah, 3bh
int 21h
jc bad
mov dx, 0aa02h
mov ax, 0effh
stc
int 21h
jnc bad
cmp ax, 0e03h
jne bad
mov dl, 3
mov ah, 0eh
clc
int 21h
jc bad
mov ah, 19h
int 21h
cmp ax, 1902h
jne bad
mov si, path
mov ah, 47h
int 21h
jc bad
cmp word [si], 'LO'
jne bad
cmp byte [si+4], 0
jne bad

; A missing serial number leaves both the caller's buffer and DTA intact.
mov dx, buffer
mov bx, 3
call missing
xor bx, bx
call missing
cmp word [buffer], 55aah
jne bad
mov dx, 0ffffh
mov ds, dx
mov bx, 4
mov ax, 6900h
int 21h
jnc bad
cmp ax, 15
jne bad
push cs
pop ds
mov dx, ok
mov ah, 9
int 21h
mov ax, 4c00h
int 21h
bad:
mov ax, 4c01h
int 21h
missing:
mov ax, 6900h
clc
int 21h
jnc bad
cmp ax, 1
jne bad
ret
logs db 'LOGS',0
ok db 'MEDIA OK',13,10,'$'
path times 64 db 0
buffer dw 55aah
       times 23 db 0cch
