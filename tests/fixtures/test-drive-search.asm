bits 16
cpu 8086
org 100h

; Leave the root cursor in the PSP and walk a nested directory separately.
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
pattern db 'c:\dir\sub\*.*',0
child times 43 db 0
