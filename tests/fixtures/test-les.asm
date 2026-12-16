cpu 8086
bits 16
org 0x100

    mov dx, [0x2c]          ; environment is one paragraph below the PSP
    mov [pointer + 2], dx
    les di, [pointer]
    cmp di, scratch + 0x10
    jne failed
    mov ax, es
    cmp ax, dx
    jne failed

    mov si, marker
    movsb                   ; ES:DI aliases DS:scratch, not the environment
    cmp byte [scratch - 1], '['
    jne failed
    cmp byte [scratch], '!'
    jne failed
    cmp byte [scratch + 1], ']'
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
marker  db '!'
pointer dw scratch + 0x10, 0    ; odd offset, then segment filled at run time
        db '['
scratch db '_', ']'
message db 'LES OK', 13, 10, '$'
