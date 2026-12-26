cpu 8086
bits 16
org 0x100

    mov es, [0x2c]         ; ES is one paragraph below DS and SS.
    mov [pointer+2], cs
    mov bx, decoy - 0x1c
    mov si, sp
    xor dx, dx
    call far [es:bx+0x1c]
back:
    cmp dx, back
    jne failed
    cmp sp, si
    jne failed
    mov bp, decoy
    call far [es:bp]
again:
    cmp dx, again
    jne failed
    cmp sp, si
    jne failed
    cmp word [decoy], 0x1234
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
callee:
    mov bp, sp
    mov dx, [bp]
    mov ax, cs
    cmp [bp+2], ax
    jne failed
    retf

message db 'ES FAR CALL OK', 13, 10, '$'
align 2, db 0
    db '['
pointer dw callee, 0
    times 12 db 0
decoy dw 0x1234, 0xffff
