cpu 8086
bits 16
org 0x100

; Live PSP: plain word, quoted pair, plain suffix. Keep DS=ES=CS.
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
    cmp cx, 17
    jne failed
    mov si, 0x81
    mov bp, si
    add bp, cx              ; retain the CR address until the suffix is complete
    cmp bp, 0x92
    jne failed
    call take
    cmp al, ' '
    jne failed
    mov di, buffer
    mov [starts], di
    mov bx, buffer + 5      ; BX reserves this word's NUL slot
    xor dx, dx              ; DL counts completed strings, DH quoted spaces
    xor ah, ah              ; AH holds the pending quote, or zero outside
    jmp short next

failed:
    mov ax, 0x4c02
    int 0x21

take:
    jcxz failed
    es lodsb
    dec cx
    ret

finish_word:
    cmp di, bx              ; exact fit, never terminate an empty fragment
    jne failed
    cmp di, spare
    jae failed
    cmp byte [di], 0xa5     ; the closing quote must not pre-write a NUL
    jne failed
    xor al, al
    stosb
    inc dl
    ret

next:
    jcxz end_tail
    call take
    cmp al, ' '
    jb failed
    je space
    cmp al, '"'
    je close_quote
    cmp al, 0x7f
    jae failed
copy:
    cmp di, bx
    jae failed
    stosb
    jmp short next

space:
    test ah, ah
    jz outside
    cmp di, buffer + 8      ; two bytes before the one quoted space
    jne failed
    inc dh
    jmp short copy          ; keep the live AL

outside:
    test dl, dl
    jnz after_quote
    call finish_word
    mov [starts+2], di
    mov bx, buffer + 10
    call take               ; only the second word can open with a quote
    cmp al, '"'
    jne failed
    mov ah, al
    jmp short next

close_quote:
    test ah, ah
    jz failed
    cmp dh, 1
    jne failed
    cmp di, bx              ; no more data fits before the outside split
    jne failed
    cmp cx, 4               ; space and DOS are still counted
    jne failed
    xor ah, ah              ; no NUL, count or new start at the quote
    jmp short next

after_quote:
    cmp dl, 1
    jne bad_tail
    cmp cx, 3
    jne bad_tail
    cmp word [starts+4], 0xa5a5
    jne bad_tail
    call finish_word        ; the space, not the quote, completes OS 3
    mov [starts+4], di
    mov bx, spare - 1
    jmp short next

bad_tail:
    jmp failed

end_tail:
    test ah, ah
    jnz bad_tail
    cmp dl, 2
    jne bad_tail
    cmp di, bx
    jne bad_tail
    cmp si, bp
    jne bad_tail
    es lodsb                ; one uncounted CR
    cmp al, 13
    jne bad_tail
    cmp si, 0x93
    jne bad_tail
    test cx, cx
    jnz bad_tail
    call finish_word

verify:
    cmp dl, 3
    jne bad_tail
    cmp di, buffer + 15
    jne bad_tail
    mov si, [starts]
    cmp si, buffer
    jne bad_tail
    mov di, expected_first
    mov cx, 6
    call compare
    mov si, [starts+2]
    cmp si, buffer + 6
    jne bad_result
    mov di, expected_middle
    mov cx, 5
    call compare
    mov si, [starts+4]
    cmp si, buffer + 11
    jne bad_result
    mov di, expected_last
    mov cx, 4
    call compare
    jmp short guards

bad_result:
    jmp failed

; Fixed nonzero lengths include each NUL or the full PSP tail through CR.
compare:
    lodsb
    cmp [di], al
    jne bad_result
    inc di
    loop compare
    xor si, si              ; each comparison must load its own start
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
    cmp word [starts+6], 0xa5a5
    jne bad_result
    cmp byte [starts+8], '}'
    jne bad_result
    mov si, 0x80
    mov di, expected_tail
    mov cx, 19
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
buffer          times 15 db 0xa5
spare           db 0xa5, ']', '{'
starts          times 4 dw 0xa5a5
                db '}'
expected_first  db 'Amiga', 0
expected_middle db 'OS 3', 0
expected_last   db 'DOS', 0
expected_tail   db 17, ' Amiga "OS 3" DOS', 13
message         db 'STARTUP QUOTED MIDDLE OK', 13, 10, '$'
