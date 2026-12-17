cpu 8086
bits 16
org 0x100

; Only two plain words or one quoted pair. DS and ES stay on the PSP.
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    ja failed
    mov si, 0x81
    mov bx, si
    add bx, cx              ; address of the uncounted CR, at most 00FFh
    mov di, buffer
    xor dx, dx              ; DH: inner space seen, DL: completed strings
    xor ah, ah              ; quoted only if the first content byte is 22h
    jcxz failed
    es lodsb
    dec cx
    cmp al, ' '
    jne failed
    jcxz failed
    es lodsb
    dec cx
    cmp al, '"'
    jne .payload
    inc ah
.next:
    jcxz .plain_end
    es lodsb
    dec cx
    cmp al, '"'
    je .close
.payload:
    cmp al, ' '
    jb failed               ; no embedded NUL, CR or other controls
    jne .store
    cmp di, buffer
    je failed               ; empty first word
    test dh, dh
    jnz failed              ; only one inner space
    inc dh
    test ah, ah
    jnz .store              ; keep the quoted space
    xor al, al              ; otherwise finish the first string
    inc dl
.store:
    cmp di, buffer_end - 1
    jae failed              ; reserve one byte for the final NUL
    stosb
    jmp short .next
.plain_end:
    test ah, ah
    jnz failed              ; missing closing quote
    jmp short finish
.close:
    test ah, ah
    jz failed               ; no opening quote
    jcxz finish             ; a closing quote must be the last counted byte

failed:
    mov ax, 0x4c02
    int 0x21

finish:
    cmp dh, 1
    jne failed
    cmp byte [di-1], ' '    ; second word must follow the space or NUL
    jbe failed
    cmp si, bx
    jne failed
    es lodsb                ; only uncounted read
    cmp al, 13
    jne failed
    cmp di, buffer_end
    jae failed
    xor al, al
    stosb
    inc dl

    cmp cx, 0
    jne failed
    cmp di, buffer + 9
    jne failed
    test ah, ah
    jnz .one
    cmp si, 0x8b
    jne failed
    cmp dl, 2
    jne failed
    mov si, two_expected
    mov dx, two_message
    jmp short .verify
.one:
    cmp si, 0x8d
    jne failed
    cmp dl, 1
    jne failed
    mov si, one_expected
    mov dx, one_message
.verify:
    mov di, buffer - 1
    mov cx, 14              ; both guards, nine constructed bytes, three spare
.compare:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .compare
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

             db '['
buffer       times 12 db 0xa5
buffer_end   db ']'
two_expected db '[Amiga', 0, 'OS', 0, 0xa5, 0xa5, 0xa5, ']'
one_expected db '[Amiga OS', 0, 0xa5, 0xa5, 0xa5, ']'
two_message  db 'STARTUP QUOTES TWO OK', 13, 10, '$'
one_message  db 'STARTUP QUOTES ONE OK', 13, 10, '$'
