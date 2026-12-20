cpu 8086
bits 16
org 0x100

; One local tail, not the PSP. DS and ES stay on the COM segment.
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    call parse
    cmp si, tail + 17       ; points at the unread guard just past CR
    jne failed
    cmp di, buffer + 13
    jne failed
    cmp cx, 0
    jne failed
    cmp dx, 2
    jne failed

    mov si, [starts]
    cmp si, buffer
    jne failed
    mov di, expected_first
    mov cx, 9
    call compare
    xor si, si              ; don't inherit the first comparison's end
    mov si, [starts+2]
    cmp si, buffer + 9
    jne failed
    mov di, expected_second
    mov cx, 4
    call compare
    cmp word [starts+4], 0
    jne failed
    cmp word [starts+6], 0xa5a5
    jne failed
    cmp byte [starts-1], '{'
    jne failed
    cmp byte [starts+8], '}'
    jne failed
    cmp byte [buffer-1], '['
    jne failed
    cmp byte [spare], 0xa5
    jne failed
    cmp byte [spare+1], ']'
    jne failed
    jmp short check_input

failed:
    mov ax, 0x4c02
    int 0x21

; Fixed nonzero lengths include each NUL or the entire guarded input.
compare:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop compare
    ret

check_input:
    mov si, tail
    mov di, expected_tail
    mov cx, 18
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

append:
    cmp di, buffer
    jb failed
    cmp di, spare           ; same bound for data and both NULs
    jae failed
    stosb
    ret

parse:
    xor cx, cx
    mov cl, [tail]
    cmp cx, 15              ; actual payload capacity, excluding CR
    jne failed
    mov si, tail + 1
    mov bp, si
    add bp, cx
    lodsb                   ; exact fit guarantees the leading byte
    dec cx
    cmp al, ' '
    jne failed
    jcxz failed
    lodsb
    dec cx
    cmp al, '"'
    jne failed
    mov ah, 1               ; quoted until the matching 22h
    xor dx, dx              ; completed strings, not tabs
    mov di, buffer
    mov [starts], di
    mov bx, di              ; start of the current nonempty fragment
.next:
    jcxz .end
    lodsb
    dec cx
    cmp al, 9
    je .tab
    cmp al, '"'
    je .close
    cmp al, ' '
    jbe bad_tail
    cmp al, 0x7f
    jae bad_tail
    test ah, ah
    jnz .copy
    cmp dx, 1               ; after the quote only a tab may precede DOS
    jne bad_tail
.copy:
    call append
    jmp short .next
.close:
    test ah, ah
    jz bad_tail             ; stray quote in the suffix
    cmp bx, buffer
    je bad_tail             ; missing inner tab
    cmp di, bx
    je bad_tail             ; empty fragment after the inner tab
    xor ah, ah              ; no output and no string completion here
    jmp short .next
.tab:
    test ah, ah
    jz .split
    cmp bx, buffer
    jne bad_tail            ; extra quoted tab
    cmp di, bx
    je bad_tail             ; empty first fragment
    call append             ; keep the original AL
    mov bx, di
    jmp short .next
.split:
    test dx, dx
    jnz bad_tail            ; no further separators in the plain suffix
    xor al, al
    call append
    inc dx
    mov [starts+2], di
    mov bx, di
    jmp short .next
.end:
    test ah, ah
    jnz bad_tail
    cmp dx, 1
    jne bad_tail
    cmp di, bx
    je bad_tail             ; empty suffix
    cmp si, bp
    jne bad_tail
    lodsb                   ; only uncounted read
    cmp al, 13
    jne bad_tail
    xor al, al
    call append
    inc dx
    mov [starts+4], cx      ; zero sentinel, fourth slot stays unused
    ret

bad_tail:
    jmp failed

tail            db 15, ' "Amiga', 9, 'OS"', 9, 'DOS', 13, 0x5a
                db '['
buffer          times 13 db 0xa5
spare           db 0xa5, ']', '{'
starts          times 4 dw 0xa5a5
                db '}'
expected_first  db 'Amiga', 9, 'OS', 0
expected_second db 'DOS', 0
expected_tail   db 15, ' "Amiga', 9, 'OS"', 9, 'DOS', 13, 0x5a
message         db 'STARTUP QUOTE TRANSITION OK', 13, 10, '$'
