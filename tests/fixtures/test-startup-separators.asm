cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    mov si, space_tail
    mov bx, space_args
    call parse
    cmp si, space_tail + 11
    jne failed
    cmp di, space_args + 9
    jne failed
    mov bx, space_args
    call verify

    mov si, tab_tail
    mov bx, tab_args
    call parse
    cmp si, tab_tail + 11
    jne failed
    cmp di, tab_args + 9
    jne failed
    mov bx, tab_args
    call verify
    mov bx, space_args
    call verify             ; the second parse must not change the first result

    mov si, space_tail
    mov di, expected_tails
    mov cx, 24              ; both records including the bytes beyond CR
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
    cmp di, dx              ; exclusive limit, including room for both NULs
    jae failed
    stosb
    ret

; SI points to the local count byte. BX addresses nine writable bytes,
; followed by a spare, two guards and fixed slots for two starts, zero, count.
starts equ 12
parse:
    xor cx, cx
    mov cl, [si]
    cmp cx, 9               ; actual payload capacity, not the PSP maximum
    jne failed
    inc si
    mov bp, si
    add bp, cx              ; only uncounted read allowed at this address
    lodsb
    dec cx
    cmp al, ' '
    jne failed
    mov di, bx
    lea dx, [bx+9]
    xor ah, ah              ; completed user strings, no program name
    mov [bx+starts], di
.next:
    jcxz .end
    lodsb
    dec cx
    cmp al, 9
    je .separator
    cmp al, ' '
    je .separator
    jb failed               ; all other controls below space
    cmp al, '"'
    je failed
    cmp al, 0x7f
    jae failed
    call append
    jmp short .next
.separator:
    test ah, ah
    jnz failed              ; only one inner separator
    cmp di, bx
    je failed               ; empty first word
    xor al, al
    call append
    inc ah
    mov [bx+starts+2], di
    jmp short .next
.end:
    cmp ah, 1
    jne failed
    cmp di, [bx+starts+2]
    je failed               ; empty second word
    cmp si, bp
    jne failed
    lodsb                   ; CX exhausted, consume exactly the trailing CR
    cmp al, 13
    jne failed
    xor al, al
    call append
    inc ah
    mov [bx+starts+4], cx   ; zero sentinel
    mov [bx+starts+6], ah
    ret

bad_result:
    jmp failed

; Compare CX bytes from a checked start, including each string's NUL.
compare:
    lodsb
    cmp [di], al
    jne bad_result
    inc di
    loop compare
    ret

verify:
    cmp sp, 0xfffc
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
    cmp word [bx+starts+4], 0
    jne bad_result
    cmp byte [bx+starts+6], 2
    jne bad_result
    cmp byte [bx+starts+7], '}'
    jne bad_result
    mov si, [bx+starts]
    cmp si, bx
    jne bad_result
    mov di, expected_args
    mov cx, 6
    call compare
    lea ax, [bx+6]
    xor si, si              ; don't reuse the end of the first comparison
    mov si, [bx+starts+2]
    cmp si, ax
    jne bad_result
    mov cx, 3
    call compare
    ret

space_tail     db 9, ' Amiga OS', 13, 0x5a
tab_tail       db 9, ' Amiga', 9, 'OS', 13, 0x6b
               db '['
space_args     times 10 db 0xa5
               db ']{'
               times 7 db 0xa5
               db '}', '['
tab_args       times 10 db 0xa5
               db ']{'
               times 7 db 0xa5
               db '}'
expected_args  db 'Amiga', 0, 'OS', 0
expected_tails db 9, ' Amiga OS', 13, 0x5a
               db 9, ' Amiga', 9, 'OS', 13, 0x6b
message        db 'STARTUP SEPARATORS OK', 13, 10, '$'
