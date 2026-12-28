bits 16
cpu 8086
org 100h

; Print the first root directory and its files. The default DTA is PSP:80h.
mov ah, 30h
int 21h
cmp ax, 4
je four
cmp ax, 1e03h
jne failed
mov dx, three
jmp short version
four:
mov dx, major
version:
mov cx, 6
call write
mov cx, 10h
mov dx, pattern
mov ah, 4eh
int 21h
jc empty
test byte [95h], 10h
jz failed
call name
mov dx, 9eh
mov ah, 3bh
int 21h
jc failed
xor cx, cx
mov dx, pattern
mov ah, 4eh
int 21h
jc empty
next:
mov dx, indent
mov cx, 2
call write
call name
mov ah, 4fh
int 21h
jnc next
empty:
cmp ax, 18
jne failed
mov ax, 4c00h
int 21h
failed:
mov ax, 4c01h
int 21h

name:
mov dx, 9eh
mov si, dx
scan:
lodsb
or al, al
jnz scan
mov cx, si
sub cx, dx
dec cx
call write
mov dx, newline
mov cx, 2
write:
mov bx, 1
mov ah, 40h
int 21h
jc failed
cmp ax, cx
jne failed
ret

three db '3.30',13,10
major db '4.00'
newline db 13,10
indent db '  '
pattern db '*.*',0
