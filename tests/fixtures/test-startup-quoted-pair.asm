cpu 8086
bits 16
org 0x100

; Two quoted strings in one live PSP tail. DS and ES stay on the COM segment.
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
    cmp cx, 19
    jne failed
    mov si, 0x81
    mov bp, si
    add bp, cx              ; keep the CR address across both words
    cmp bp, 0x94
    jne failed
    call take
    cmp al, ' '
    jne failed
    mov di, buffer
    mov [starts], di
    xor dl, dl              ; completed strings, not closing quotes
    xor ah, ah              ; pending delimiter, zero outside quotes
    jmp short open_quote

failed:
    mov ax, 0x4c02
    int 0x21

take:
    jcxz failed
    es lodsb
    dec cx
    ret

terminate:
    cmp di, spare
    jae failed
    cmp byte [di], 0xa5     ; neither close may have written its NUL
    jne failed
    xor al, al
    stosb
    inc dl
    ret

open_quote:
    call take
    cmp al, '"'
    jne failed
    mov ah, al
    xor dh, dh              ; each word needs its own inner space
    mov bx, di              ; start of the current fragment
next:
    call take
    cmp al, ' '
    jb failed
    je space
    cmp al, 0x7f
    jae failed
    cmp ah, '"'             ; only a space may follow the first close
    jne failed
    cmp al, ah
    je close_quote
copy:
    cmp di, spare - 1       ; reserve the final NUL
    jae failed
    test dl, dl
    jnz .store
    cmp di, buffer + 8      ; also reserve the first NUL and second string
    jae failed
.store:
    stosb
    jmp short next

space:
    test ah, ah
    jz split
    test dh, dh
    jnz failed
    cmp di, bx
    je failed               ; empty left fragment
    inc dh
    lea bx, [di+1]          ; right fragment starts after the retained space
    jmp short copy          ; keep AL unchanged

close_quote:
    cmp dh, 1
    jne bad_tail
    cmp di, bx
    jbe bad_tail            ; empty right fragment
    xor ah, ah              ; no store, completion or new start here
    test dl, dl
    jnz last_close
    cmp cx, 8
    jne bad_tail
    jmp short next

split:
    cmp cx, 7
    jne bad_tail
    test dl, dl
    jnz bad_tail
    cmp di, buffer + 8
    jne bad_tail
    cmp word [starts+2], 0xa5a5
    jne bad_tail
    call terminate
    mov [starts+2], di
    jmp open_quote

bad_tail:
    jmp failed

last_close:
    cmp dl, 1
    jne bad_tail
    test ah, ah
    jnz bad_tail
    test cx, cx
    jnz bad_tail
    cmp si, bp
    jne bad_tail
    es lodsb                ; exactly one uncounted byte
    cmp al, 13
    jne bad_tail
    cmp si, 0x95
    jne bad_tail
    test cx, cx
    jnz bad_tail
    call terminate

verify:
    cmp dl, 2
    jne bad_tail
    cmp di, buffer + 15
    jne bad_tail
    mov si, [starts]
    cmp si, buffer
    jne bad_tail
    mov di, expected_first
    mov cx, 9
    call compare
    xor si, si              ; the second offset must come from the table
    mov si, [starts+2]
    cmp si, buffer + 9
    jne bad_result
    mov di, expected_second
    mov cx, 6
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
    mov cx, 21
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
starts          times 3 dw 0xa5a5
                db '}'
expected_first  db 'Amiga OS', 0
expected_second db 'DOS 3', 0
expected_tail   db 19, ' "Amiga OS" "DOS 3"', 13
message         db 'STARTUP QUOTED PAIR OK', 13, 10, '$'
