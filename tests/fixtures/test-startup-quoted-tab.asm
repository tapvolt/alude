cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    mov si, plain_tail
    mov dx, 9
    mov bx, plain_args
    call parse
    cmp si, plain_tail + 11
    jne failed
    cmp di, plain_args + 9
    jne failed
    call verify_plain

    mov si, quoted_tail
    mov dx, 11
    mov bx, quoted_args
    call parse
    cmp si, quoted_tail + 13
    jne failed
    cmp di, quoted_args + 9
    jne failed
    call verify_quoted
    call verify_plain       ; catch writes to the first result during the second parse

    mov si, plain_tail
    mov di, expected_tails
    mov cx, 12 + 14         ; both records including the guards beyond CR
    call compare
    mov bp, sp
    cmp bp, 0xfffe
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

append:
    cmp di, dx              ; exclusive limit for data and NULs alike
    jae failed
    stosb
    ret

; Copy one nonempty fragment. Return the consumed tab or quote in AL,
; or zero at the counted end. AH holds the opening quote mode throughout.
fragment:
    push bx
    mov bx, di
.next:
    jcxz .end
    lodsb
    dec cx
    cmp al, 9
    je .done
    cmp al, '"'
    je .done
    cmp al, ' '
    jbe failed
    cmp al, 0x7f
    jae failed
    call append
    jmp short .next
.end:
    xor al, al
.done:
    cmp di, bx
    je failed
    pop bx
    ret

; SI: local count byte, DX: payload capacity. BX: nine writable bytes,
; a spare, two guards, three fixed near-offset slots and a string count.
starts equ 12
count  equ starts + 6
parse:
    xor cx, cx
    mov cl, [si]
    cmp cx, dx              ; require an exact fit before locating the CR
    jne failed
    inc si
    mov bp, si
    add bp, cx
    jcxz failed
    lodsb
    dec cx
    cmp al, ' '
    jne failed
    mov di, bx
    lea dx, [bx+9]
    xor ah, ah
    mov [bx+count], ah
    jcxz failed
    cmp byte [si], '"'
    jne .first
    inc ah
    inc si
    dec cx
.first:
    mov [bx+starts], di
    call fragment
    cmp al, 9
    jne bad_tail
    test ah, ah
    jnz .keep_tab
    xor al, al
    call append
    inc byte [bx+count]
    mov [bx+starts+2], di
    jmp short .second
.keep_tab:
    call append             ; retain the original 09h, not a space
.second:
    call fragment
    test ah, ah
    jz .plain
    cmp al, '"'
    jne bad_tail
    jmp short .end
.plain:
    test al, al             ; neither tab nor quote may follow the second word
    jnz bad_tail
.end:
    cmp cx, 0               ; no bytes after a closing quote
    jne bad_tail
    cmp si, bp
    jne bad_tail
    lodsb                   ; only uncounted read
    cmp al, 13
    jne bad_tail
    xor al, al
    call append
    inc byte [bx+count]
    test ah, ah
    jnz .one
    mov [bx+starts+4], cx   ; zero sentinel after two starts
    ret
.one:
    mov [bx+starts+2], cx   ; leave the third word untouched
    ret

bad_tail:
    jmp failed

; Both callers supply an independent base. Validate the first start before use.
verify_buffer:
    cmp sp, 0xfffa          ; verifier and this call above the entry word
    jne bad_result
    cmp cx, 0
    jne bad_result
    cmp byte [bx-1], '['
    jne bad_result
    cmp byte [bx+9], 0xa5
    jne bad_result
    cmp byte [bx+10], ']'
    jne bad_result
    cmp byte [bx+starts-1], '{'
    jne bad_result
    cmp byte [bx+count+1], '}'
    jne bad_result
    mov si, [bx+starts]
    cmp si, bx
    jne bad_result
    ret

bad_result:
    jmp failed

verify_plain:
    mov bx, plain_args
    call verify_buffer
    cmp byte [bx+count], 2
    jne bad_result
    cmp word [bx+starts+4], 0
    jne bad_result
    mov di, expected_plain
    mov cx, 6
    call compare
    xor si, si              ; don't inherit the first comparison's end
    mov si, [bx+starts+2]
    cmp si, plain_args + 6
    jne bad_result
    mov cx, 3
    jmp short compare

verify_quoted:
    mov bx, quoted_args
    call verify_buffer
    cmp byte [bx+count], 1
    jne bad_result
    cmp word [bx+starts+2], 0
    jne bad_result
    cmp word [bx+starts+4], 0xa5a5
    jne bad_result
    mov di, expected_quoted
    mov cx, 9

; Compare fixed nonzero lengths, including the NUL for each string.
compare:
    lodsb
    cmp [di], al
    jne bad_result
    inc di
    loop compare
    ret

plain_tail      db 9,  ' Amiga', 9, 'OS', 13, 0x5a
quoted_tail     db 11, ' "Amiga', 9, 'OS"', 13, 0x6b
                db '['
plain_args      times 10 db 0xa5
                db ']{'
                times 7 db 0xa5
                db '}', '['
quoted_args     times 10 db 0xa5
                db ']{'
                times 7 db 0xa5
                db '}'
expected_plain  db 'Amiga', 0, 'OS', 0
expected_quoted db 'Amiga', 9, 'OS', 0
expected_tails  db 9,  ' Amiga', 9, 'OS', 13, 0x5a
                db 11, ' "Amiga', 9, 'OS"', 13, 0x6b
message         db 'STARTUP QUOTED TAB OK', 13, 10, '$'
