cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    mov ax, 0x1e02          ; synthetic input, not a DOS selector
    mov si, 0x1234
    mov di, skipped
    call copy_name
    test dx, dx
    jnz failed
    cmp si, 0x1234
    jne failed
    cmp di, skipped
    jne failed
    mov cx, skipped_end - buffers
    call verify

    mov dx, cs
    mov ah, 0x30
    int 0x21
    cmp ax, 0x1e03
    jne failed
    or bx, cx
    jnz failed
    cmp dx, 0x0200
    jne failed
    mov di, live            ; pass the returned AL unchanged
    call copy_name
    cmp di, live + 11
    jne failed
    call check_copy

    mov ax, 0x1e04          ; distinguish >= 3 from equality alone
    mov di, later
    call copy_name
    cmp di, later + 11
    jne failed
    call check_copy
    mov cx, buffers_end - buffers
    call verify             ; recheck the skipped buffer too
    cmp sp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

failed:
    mov ax, 0x4c02
    int 0x21

check_copy:
    cmp dx, 11              ; includes the NUL, not the pad
    jne failed
    cmp si, 15
    jne failed
    cmp cx, 1
    jne failed
    jmp short check_state

; Compare the guarded prefix or all three buffers against independent bytes.
verify:
    mov si, expected
    mov di, buffers
.next:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .next
check_state:
    mov ax, es
    cmp ax, 0x0200
    jne failed
    cmp sp, 0xfffc          ; only the checker's return IP above the entry word
    jne failed
    cmp word [bp], 0
    jne failed
    ret

; AL major, DS:DI destination. Return DX bytes written, zero only on skip.
copy_name:
    xor dx, dx
    cmp al, 3
    jb .skip
    mov es, [0x2c]
    mov ax, es
    cmp ax, 0x01ff
    jne failed
    xor si, si
    es lodsb                ; empty list, then one following string
    test al, al
    jnz failed
    es lodsb
    test al, al
    jnz failed
    es lodsb
    cmp al, 1
    jne failed
    es lodsb
    test al, al
    jnz failed

    mov cx, 16 - 4          ; ES:0010 aliases PSP:0000
.copy:
    cmp cx, 1               ; leave the pad unread
    jbe failed
    cmp dx, 11              ; leave the destination spare untouched
    jae failed
    es lodsb
    dec cx
    mov [di], al            ; DS still addresses local storage
    inc di
    inc dx
    test al, al
    jnz .copy
    mov ax, ds
    mov es, ax
.skip:
    ret

buffers     db '['
skipped     times 12 db 0xa5
            db ']'
skipped_end:
            db '<'
live        times 12 db 0xa5
            db '>', '{'
later       times 12 db 0xa5
            db '}'
buffers_end:

expected    db '['
            times 12 db 0xa5
            db ']'
            db '<C:\APP.COM', 0, 0xa5, '>'
            db '{C:\APP.COM', 0, 0xa5, '}'
message     db 'STARTUP VERSION OK', 13, 10, '$'
