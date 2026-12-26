cpu 8086
bits 16
org 0x100

    mov si, source
    mov cx, 0x8000
    mov ax, 0xffff
    add ax, 1           ; seed CF for the odd word load
    lodsw
    adc ax, ax          ; AX=1, CF=1
    adc cx, cx          ; CX=1, CF=1
    adc cx, byte 1      ; CX=3, CF=0
    jc failed
    cmp ax, 1
    jne failed
    cmp cx, 3
    jne failed

    mov ax, 0xff5a
    cmp ax, 0xffff      ; seed CF
    adc ah, 0           ; 80 D4 00, FFh + carry wraps to zero
    jnc failed
    jnz failed
    cmp ax, 0x005a
    jne failed
    adc ah, 0           ; equal comparison cleared carry
    jne failed
    cmp ax, 0x005a
    jne failed

    mov bx, 1
    mov ax, 0x8000
    cmp bx, 2
    sbb ax, [source]    ; equal words with incoming borrow
    jnc failed
    cmp ax, 0xffff
    jne failed

    mov si, marker
    test byte [si], 1
    jz failed

    mov dx, 0
    mov cx, 1
    cmp cx, cx
    sbb cx, cx
    test dl, 0x80
    jz redirected
    jmp failed
redirected:
    cmp cx, 0
    jne failed
    mov cx, 1
    cmp cx, word 2
    sbb cx, cx
    cmp cx, 0xffff
    jne failed

    mov ax, 0x1e03
    mov [marker], al
    cmp ax, 0x1e03
    jne failed
    cmp byte [marker], 3
    jne failed

    cld
    mov si, message
    mov di, copied
    mov cx, 1
    stc
    db 0x13, 0xc9           ; ADC CX,CX in register-destination direction
    rep movsb
    cmp di, copied + 3
    jne failed
    cmp word [copied], 0x4441
    jne failed
    cmp byte [copied + 2], 'C'
    jne failed
    cmp byte [copied + 3], 0
    jne failed

    mov dx, message
    mov cx, message_end - message
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
source: dw 0x8000
message: db 'ADC OK', 13, 10
message_end:
marker: db 0x0f
copied: times 4 db 0
