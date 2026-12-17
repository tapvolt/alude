cpu 8086
bits 16
org 0x100

    mov bp, sp
    mov dx, es              ; PSP
    mov di, [2]             ; exclusive launch end
    mov si, di
    sub si, dx              ; total launch paragraphs
    mov bx, si
    mov ax, 0x4aab
    stc
    int 0x21                ; same size
    jc failed
    cmp ax, 0x4aab
    jne failed
    cmp bx, si
    jne failed

    mov bx, 0x1000          ; shrink unless already at minimum RAM
    mov cx, 0x1204
    stc
    int 0x21
    jc failed
    cmp cx, 0x1204
    jne failed
    cmp [2], di             ; launch word, not the current end
    jne failed

    mov bx, si
    inc bx                  ; one too many, CF still clear
    int 0x21
    jnc failed
    cmp ax, 8
    jne failed
    cmp bx, si              ; maximum total, not the free suffix
    jne failed

    mov bx, si
    mov ah, 0x4a
    int 0x21                ; restore the saved size
    jc failed
    mov ax, es
    cmp ax, dx
    jne failed
    cmp sp, bp
    jne failed
    cmp word [bp], 0        ; entry return word through SS
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db 'RESIZE OK', 13, 10, '$'
