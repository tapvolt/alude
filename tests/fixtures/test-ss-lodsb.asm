cpu 8086
bits 16
org 0x100

    mov dx, ss
    mov bx, dx
    inc bx
    cld
    mov si, source
    mov ax, 0x5a00
    mov ss, bx              ; SS:source now aliases DS:source+16
    ss lodsb
    mov bl, al
    lodsb                   ; back to DS:source+1, not SS:source+1
    mov ss, dx              ; restore before using the entry stack
    cmp bl, 'S'
    jne failed
    cmp ax, 0x5a64
    jne failed
    cmp si, source+2
    jne failed

    mov bx, dx
    inc bx
    mov ax, 0x5a37
    mov ss, bx
    mov [ss:store], ax
    mov ss, dx
    cmp word [store], 0
    jne failed
    cmp word [store + 16], ax
    jne failed

    mov ax, dx
    inc ax
    mov bx, saved
    mov ss, ax
    mov [ss:bx], ss
    mov ss, dx
    cmp word [saved], 0
    jne failed
    cmp word [saved + 16], ax
    jne failed

    mov bx, saved_sp - 4
    mov cx, sp
    mov ss, ax
    mov [ss:bx + 4], sp
    mov ss, dx
    cmp sp, cx
    jne failed
    cmp word [saved_sp], 0
    jne failed
    cmp word [saved_sp + 16], cx
    jne failed

    mov cx, ds
    mov ss, ax
    mov [ss:saved_ds], ds
    mov ss, dx
    cmp word [saved_ds], 0
    jne failed
    cmp word [saved_ds + 16], cx
    jne failed

    mov ss, ax
    mov ds, ax
    mov ds, [ss:saved_ds]   ; restore the PSP segment through the shifted SS
    mov ss, dx
    mov bx, ds
    cmp bx, cx
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

source db 'Dd'
    times 16-($-source) db 0
    db 'Ss'
message db 'SS LODSB OK', 13, 10, '$'
store: times 18 db 0
saved: times 18 db 0
saved_sp: times 18 db 0
saved_ds: times 18 db 0
