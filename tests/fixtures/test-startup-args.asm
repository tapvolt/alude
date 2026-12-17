cpu 8086
bits 16
org 0x100

    mov si, sp
    cmp si, 0xfffe
    jne failed
    mov bp, sp
    cmp word [bp], 0
    jne failed
    xor di, di              ; no callee marker yet
    call word [slot]        ; no saved CS: hook returns with near RET
after_hook:
    cmp di, 1
    jne failed
    cmp sp, si
    jne failed

    ; Two words, a relative call and caller cleanup are probe choices.
    push word [first]
    push word [second]
    call worker
after_worker:
    cmp sp, 0xfffa          ; RET consumed only the return IP
    jne failed
    cmp di, 2
    jne failed
    pop dx
    pop ax
    cmp dx, 0xabcd
    jne failed
    cmp ax, 0x1234
    jne failed
    cmp sp, si
    jne failed
    jmp short verify

hook:
    mov bp, sp
    cmp bp, 0xfffc
    jne failed
    cmp word [bp], after_hook
    jne failed
    cmp word [bp+2], 0
    jne failed
    mov di, 1
    ret

failed:
    mov ax, 0x4c01
    int 0x21

worker:
    mov bp, sp
    cmp di, 1
    jne failed
    cmp bp, 0xfff8
    jne failed
    cmp word [bp], after_worker
    jne failed
    cmp word [bp+2], 0xabcd ; second push is closest to the return IP
    jne failed
    cmp word [bp+4], 0x1234
    jne failed
    cmp word [bp+6], 0
    jne failed
    mov di, 2
    ret

verify:
    mov bp, sp
    cmp word [bp], 0
    jne failed
    cmp byte [slot-1], '['
    jne failed
    cmp word [slot], hook
    jne failed
    cmp byte [slot+2], ']'
    jne failed
    cmp byte [first-1], '<'
    jne failed
    cmp [first], ax
    jne failed
    cmp byte [first+2], '>'
    jne failed
    cmp byte [second-1], '{'
    jne failed
    cmp [second], dx
    jne failed
    cmp byte [second+2], '}'
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

align 2, db 0
       db '['
slot   dw hook
       db ']', '<'
first  dw 0x1234
       db '>', '{'
second dw 0xabcd
       db '}'
message db 'STARTUP ARGS OK', 13, 10, '$'
