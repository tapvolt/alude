cpu 8086
bits 16
org 0x100

; The last counted byte is a quote. The next two bytes are CR and code.
    mov ax, cs
    cmp ax, 0x0200
    jne failed
    mov bx, ds
    cmp bx, ax
    jne failed
    mov bx, es
    cmp bx, ax
    jne failed
    mov bx, ss
    cmp bx, ax
    jne failed
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    jne failed
    mov si, 0x81
    mov bx, si
    add bx, cx              ; retain the address of the uncounted CR
    cmp bx, 0xff
    jne failed
    jcxz failed
    es lodsb
    dec cx
    cmp al, ' '
    jne failed
    jcxz failed
    es lodsb
    dec cx
    cmp al, '"'
    je quoted

failed:
    mov ax, 0x4c02
    int 0x21

; Both comparisons cover exactly 128 bytes. Neither reads the entry opcode.
compare:
    mov cx, 128
.next:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .next
    ret

quoted:
    mov ah, al              ; pending delimiter, zero only after a match
    mov di, buffer
    xor dx, dx              ; completed strings
.next:
    jcxz .end
    es lodsb
    dec cx
    cmp al, ah
    je .close
    cmp al, '0'
    jne failed
    cmp di, spare - 1       ; reserve the last writable byte for NUL
    jae failed
    stosb
    jmp short .next
.close:
    xor ah, ah
.end:
    test ah, ah
    jnz failed              ; exhausted without a closing quote
    test cx, cx
    jnz failed              ; quote before the last counted byte
    cmp si, bx
    jne failed
    es lodsb                ; exactly one uncounted byte at 00FFh
    cmp al, 13
    jne failed
    cmp si, 0x100
    jne failed
    test cx, cx
    jnz failed
    cmp di, spare - 1       ; NUL must fill the last slot
    jne failed
    xor al, al
    stosb
    inc dx

verify:
    cmp dx, 1
    jne failed
    cmp di, buffer + 124
    jne failed
    mov si, buffer - 1
    mov di, expected_result
    call compare            ; guards, 123 digits, NUL and two spare bytes
    mov si, 0x80
    mov di, expected_tail
    call compare            ; original count through CR inclusive
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

                db '['
buffer          times 124 db 0xa5
spare           db 0xa5, 0xa5, ']'
expected_result db '['
                times 123 db '0'
                db 0, 0xa5, 0xa5, ']'
expected_tail   db 126, ' "'
                times 123 db '0'
                db '"', 13
message         db 'STARTUP QUOTED LIMIT OK', 13, 10, '$'
