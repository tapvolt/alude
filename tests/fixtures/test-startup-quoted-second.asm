cpu 8086
bits 16
org 0x100

; One plain word, then a quoted pair, from the live PSP.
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
    cmp cx, 13
    jne failed
    mov si, 0x81
    mov bx, si
    add bx, cx              ; keep the uncounted CR address throughout
    cmp bx, 0x8e
    jne failed
    call take
    cmp al, ' '
    jne failed
    mov di, buffer
    mov [starts], di
    mov bp, di              ; start of the current nonempty fragment
    xor dx, dx              ; DL counts completed strings, DH counts quoted spaces
    xor ah, ah              ; nonzero only inside quotes
    jmp short next

failed:
    mov ax, 0x4c02
    int 0x21

take:
    jcxz failed             ; running out before the closing quote is an error
    es lodsb
    dec cx
    ret

next:
    call take
    cmp al, '"'
    je close_quote
    cmp al, 0x7f
    jae failed
    cmp di, spare - 1       ; always reserve the final NUL
    jae failed
    cmp al, ' '
    jb failed               ; controls, including embedded CR
    je space
    test ah, ah
    jnz .copy
    cmp di, spare - 2       ; plain data must leave room for both NULs
    jae failed
.copy:
    stosb
    jmp short next

space:
    cmp di, bp
    je failed               ; empty fragment on either side of the opening quote
    test ah, ah
    jnz .retain
    xor al, al
    stosb                   ; outside: finish the plain word
    inc dl
    mov [starts+2], di
    mov bp, di
    call take               ; only here can the second word open with a quote
    cmp al, '"'
    jne failed
    mov ah, al
    jmp short next
.retain:
    test dh, dh
    jnz failed
    inc dh
    stosb                   ; inside: keep the live space
    mov bp, di
    jmp short next

close_quote:
    test ah, ah
    jz failed               ; stray quote in the first word
    xor ah, ah
    test cx, cx
    jnz failed              ; only the last counted byte may close the pair
    cmp dh, 1
    jne failed
    cmp di, bp
    je failed               ; empty final fragment
    cmp si, bx
    jne failed
    es lodsb                ; exactly one uncounted byte
    cmp al, 13
    jne bad_result
    cmp si, 0x8f
    jne bad_result
    test cx, cx
    jnz bad_result
    cmp di, spare
    jae bad_result
    xor al, al
    stosb
    inc dl

verify:
    test ah, ah
    jnz bad_result
    cmp dl, 2
    jne bad_result
    cmp di, buffer + 11
    jne bad_result
    mov si, [starts]
    cmp si, buffer
    jne bad_result
    mov di, expected_first
    mov cx, 6
    call compare
    xor si, si              ; don't inherit the first comparison's end
    mov si, [starts+2]
    cmp si, buffer + 6
    jne bad_result
    mov di, expected_second
    mov cx, 5
    call compare
    jmp short guards

bad_result:
    jmp failed

; Fixed nonzero lengths include the NULs or the entire tail through CR.
compare:
    lodsb
    cmp [di], al
    jne bad_result
    inc di
    loop compare
    ret

guards:
    cmp byte [buffer-1], '['
    jne bad_result
    cmp byte [spare], 0xa5
    jne bad_result
    cmp byte [spare+1], ']'
    jne bad_result
    cmp byte [starts-1], '{'
    jne bad_result
    cmp word [starts+4], 0xa5a5
    jne bad_result
    cmp byte [starts+6], '}'
    jne bad_result
    mov si, 0x80
    mov di, expected_tail
    mov cx, 15
    call compare
    mov bp, sp
    cmp bp, 0xfffe
    jne bad_result
    cmp word [bp], 0
    jne bad_result
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

                db '['
buffer          times 11 db 0xa5
spare           db 0xa5, ']', '{'
starts          times 3 dw 0xa5a5
                db '}'
expected_first  db 'Amiga', 0
expected_second db 'OS 3', 0
expected_tail   db 13, ' Amiga "OS 3"', 13
message         db 'STARTUP QUOTED SECOND OK', 13, 10, '$'
