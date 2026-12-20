cpu 8086
bits 16
org 0x100

; One live PSP tail per launch. DS and ES stay on the COM segment.
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    call parse
    cmp cx, 0
    jne failed
    cmp di, buffer + 6
    jne failed
    cmp dl, 1
    jne failed

    ; Check the observed form against the entire original tail, count to CR.
    test dh, dh
    jnz .quoted
    cmp si, 0x88
    jne failed
    mov di, expected_plain
    mov cx, 8
    mov dx, plain_message
    jmp short .verify
.quoted:
    cmp dh, 1
    jne failed
    cmp si, 0x8a
    jne failed
    mov di, expected_quoted
    mov cx, 10
    mov dx, quoted_message
.verify:
    mov si, 0x80
    call compare
    mov si, buffer - 1
    mov di, expected_result
    mov cx, 10              ; two guards, five letters, NUL and two spare bytes
    call compare
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

failed:
    mov ax, 0x4c02
    int 0x21

; All comparison lengths are fixed and nonzero.
compare:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop compare
    ret

parse:
    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    ja failed
    mov si, 0x81
    mov bx, si
    add bx, cx              ; uncounted CR at or below 00FFh
    jcxz failed
    es lodsb
    dec cx
    cmp al, ' '
    jne failed

    mov di, buffer
    xor dx, dx              ; DH remembers the form, DL counts completed strings
    xor ah, ah              ; AH is set only while inside quotes
    jcxz failed
    cmp byte [si], '"'
    jne .next               ; leave the first plain letter for the common loop
    inc si
    dec cx
    mov ah, 1
    mov dh, 1
.next:
    jcxz .end
    es lodsb
    dec cx
    cmp al, '"'
    je .close
    cmp al, ' '
    jbe failed              ; no separators or controls in this single word
    cmp al, 0x7f
    jae failed
    cmp di, spare - 1
    jae failed              ; reserve the last writable byte for NUL
    stosb
    jmp short .next
.close:
    test ah, ah
    jz failed               ; stray quote
    xor ah, ah
.end:
    cmp cx, 0               ; nothing may follow the closing quote
    jne failed
    test ah, ah
    jnz failed              ; missing closing quote
    cmp di, buffer
    je failed               ; empty word
    cmp si, bx
    jne failed
    es lodsb                ; only uncounted read
    cmp al, 13
    jne failed
    cmp di, spare
    jae failed
    xor al, al
    stosb
    inc dl
    ret

                db '['
buffer          times 6 db 0xa5
spare           db 0xa5, 0xa5, ']'
expected_result db '[Amiga', 0, 0xa5, 0xa5, ']'
expected_plain  db 6, ' Amiga', 13
expected_quoted db 8, ' "Amiga"', 13
plain_message   db 'STARTUP SINGLE WORD PLAIN OK', 13, 10, '$'
quoted_message  db 'STARTUP SINGLE WORD QUOTED OK', 13, 10, '$'
