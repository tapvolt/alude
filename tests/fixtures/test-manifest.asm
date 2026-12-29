bits 16
cpu 8086
org 100h

; Find regular files in the initial root. Default DTA = PSP:80h.
xor cx, cx
mov dx, pattern
mov ah, 4eh
int 21h
jc finished
next:
    mov si, 9eh
    mov dx, si
scan:
    lodsb
    or al, al
    jnz scan
    mov cx, si
    sub cx, dx
    dec cx
    call write

    ; Divide BP:SI by ten, carrying the high remainder into the low DIV.
    ; Build at least one digit, backwards, ahead of the fixed CRLF.
    mov bp, [9ch]
    mov si, [9ah]
    mov di, newline
    mov bx, 10
digit:
    xor dx, dx
    mov ax, bp
    div bx
    mov bp, ax
    mov ax, si
    div bx
    mov si, ax
    add dl, '0'
    dec di
    mov [di], dl
    or ax, bp
    jnz digit
    dec di
    mov byte [di], ','
    mov dx, di
    mov cx, endline
    sub cx, dx
    call write
    mov ah, 4fh
    int 21h
    jnc next
finished:
    cmp ax, 18
    jne failed
    mov ax, 4c00h
    int 21h
failed:
    mov ax, 4c01h
    int 21h

write:
    mov bx, 1
    mov ah, 40h
    int 21h
    jc failed
    cmp ax, cx
    jne failed
    ret

pattern db '*.*',0
times 11 db 0
newline db 13,10
endline:
