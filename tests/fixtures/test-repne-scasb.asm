cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; environment segment, DS still points to the PSP
    cld
    mov di, 4               ; start of C:\APP.COM
    mov cx, 13
    xor al, al              ; incoming ZF set: still scan for the NUL
    repne scasb
    jne failed
    cmp di, 0x0f
    jne failed
    cmp cx, 2
    jne failed

    mov di, 0x0d            ; backward through M, O, C
    mov cx, 10
    mov al, 'C'
    std
    repne scasb
    cld
    jne failed
    cmp di, 0x0a
    jne failed
    cmp cx, 7
    jne failed

    mov di, 5               ; stop just before the C in .COM
    mov cx, 6
    repne scasb
    je failed
    cmp di, 0x0b
    jne failed
    cmp cx, 0
    jne failed

    mov di, 4
    mov cx, 3
    mov al, 'C'             ; match C then stop on the colon
    repe scasb
    je failed
    cmp di, 6
    jne failed
    cmp cx, 1
    jne failed

    push ds
    pop es
    mov di, words
    mov cx, 16
    mov ax, 0x0101
    push ax
    repe scasw
    pop ax
    je equal
    jmp failed
equal:
    cmp di, words + 32
    jne failed
    cmp cx, 0
    jne failed

    mov di, words
    mov al, 1
    scasb                   ; CX is zero, compare anyway
    jne failed
    cmp di, words + 1
    jne failed
    cmp cx, 0
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

message db 'REPNE SCASB OK', 13, 10, '$'
words: times 16 dw 0x0101
