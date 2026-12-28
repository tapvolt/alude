bits 16
cpu 8086
org 100h

; Leave the root cursor in the PSP and walk a nested directory separately.
mov si, buffer
xor dx, dx
mov ah, 47h
int 21h
jc fail
cmp byte [si], 0
jne fail
mov dx, root
mov cx, 10h
mov ah, 4eh
int 21h
jc fail
cmp byte [95h], 10h
jne fail
cmp byte [9eh], 'D'
jne fail
mov dx, child
mov ah, 1ah
int 21h
mov dx, folder
mov ah, 3bh
int 21h
jc fail
mov dx, subdir
mov ah, 3bh
int 21h
jc fail
mov dl, 3
mov ah, 47h
int 21h
jc fail
cmp word [si], 'DI'
jne fail
cmp word [si+4], 'SU'
jne fail
cmp word [si+6], 'B'
jne fail
mov cx, 8
mov dx, pattern
mov ah, 4eh
int 21h
jnc fail
cmp ax, 18
jne fail
mov dx, pattern
xor cx, cx
mov ah, 4eh
int 21h
jc fail
cmp word [child+30], 'HI'
jne fail
cmp word [child+26], 1234h
jne fail
mov dx, 80h
mov ah, 1ah
int 21h
mov ah, 4fh
int 21h
jc fail
cmp byte [9eh], 'Z'
jne fail
mov dx, child
mov ah, 1ah
int 21h
mov ah, 4fh
int 21h
jc fail
cmp byte [child+30], 'Y'
jne fail
mov ah, 4fh
int 21h
jnc fail
cmp ax, 18
jne fail
mov ax, 4c00h
int 21h
fail:
mov ax, 4c01h
int 21h
root db 'C:\*.*',0
folder db 'c:dir',0
subdir db '.\sub',0
parent db '..',0
pattern db '*.*',0
buffer times 64 db 0
child times 43 db 0
