bits 16
cpu 8086
org 100h

; Check AX, carry and DX. The caller's DX must survive.
%macro request 2
    mov ax, 4401h
    mov dx, %1
%if %2
    clc
    int 21h
    jnc fail
%else
    stc
    int 21h
    jc fail
%endif
    cmp ax, 4400h * (%2 = 0) + %2
    jne fail
    cmp dx, %1
    jne fail
%endmacro

xor bx, bx
mov ax, 4400h
int 21h
jc fail
or dh, 1
mov ax, 4401h
int 21h
jc fail
cmp dx, 100h
jne fail
request 0, 0
mov bx, 2
mov ah, 45h
int 21h
jc fail
mov bx, ax
request 1ffh, 0
request 200h, 13
mov ax, 4400h
int 21h
jc fail
or dx, dx
jnz fail
mov ah, 3eh
int 21h
jc fail
request 0ffffh, 6
mov bx, 100h
request 100h, 6
mov ax, 4c00h
int 21h
fail:
mov ax, 4c01h
int 21h
