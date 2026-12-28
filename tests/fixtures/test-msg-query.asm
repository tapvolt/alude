bits 16
cpu 8086
org 100h

; Optional addresses. A caller can seed either a null or a non-null fallback.
xor di, di
mov es, di
mov ax, 122eh
mov dx, 0ab00h
stc
int 2fh
jnc bad
mov bx, es
or bx, di
jnz bad
mov bx, 0ffffh
mov es, bx
mov di, 0fffeh
mov dl, 2
mov ah, 12h
clc
int 2fh
jc bad
cmp ax, 122eh
jne bad
mov bx, es
cmp bx, 0ffffh
jne bad
cmp di, 0fffeh
jne bad
cmp dx, 0ab02h
jne bad
mov dl, 4
int 2fh
mov dl, 6
int 2fh
mov dl, 8
int 2fh
cmp ax, 122eh
jne bad

; Save the default, install an IRET handler, then restore the exact pair.
mov ax, 352fh
int 21h
push es
push bx
mov dx, handler
mov ax, 252fh
int 21h
mov ax, 122eh
mov dl, 0
int 2fh
cmp ax, 0cafeh
jne bad
pop dx
pop ds
mov ax, 252fh
int 21h
push cs
pop ds
mov dl, 8
mov ax, 122eh
int 2fh
cmp ax, 122eh
jne bad
mov dx, message
mov ah, 9
int 21h
mov ax, 4c00h
int 21h
bad:
mov ax, 4c01h
int 21h
handler:
mov ax, 0cafeh
iret
message db 'QUERY OK',13,10,'$'
