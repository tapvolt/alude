cpu 8086
bits 16
org 0x100

    mov dx, cs
    mov [cs:saved_cs], dx
    mov ah, 0x30
    int 0x21
    mov bx, [saved_cs]
    mov cx, [0x2c]          ; environment is one paragraph below the PSP
    mov ds, cx
    mov [0x0311], ax        ; 0115h: A3 saves DOS version at PSP:0301
    mov ax, [2]             ; A1 reads the environment string count
    cmp ax, 1
    jne failed
    mov ds, bx
    mov ax, [0x0301]        ; same word through the restored DS
    cmp ax, 0x1e03
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

saved_cs dw 0
message db 'AX OK', 13, 10, '$'
