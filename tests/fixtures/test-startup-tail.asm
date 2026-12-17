cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    mov di, argument
    call check_spare       ; even the future NUL slot starts nonzero

    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    ja failed
    mov bx, cx             ; keep the original count, excluding CR
    mov si, 0x81
    mov di, argument
    xor dx, dx             ; number of user arguments
    jcxz .cr
    es lodsb
    cmp al, ' '
    jne failed
    dec cx
    jcxz failed            ; one empty host string is not an empty tail
.copy:
    cmp di, argument_end - 1
    jae failed             ; reserve the last byte for NUL
    es lodsb
    cmp al, ' '
    jbe failed             ; no extra separators, early CR or controls
    stosb
    loop .copy
    inc dx
.cr:
    lea ax, [bx+0x81]
    cmp si, ax
    jne failed
    es lodsb               ; the only uncounted read, at most PSP:00FF
    cmp al, 13
    jne failed
    test dx, dx
    jz verify
    cmp di, argument_end
    jae failed
    xor al, al
    stosb
    jmp short verify

failed:
    mov ax, 0x4c02
    int 0x21

; Check all bytes from DI to the right guard, excluding the guard.
check_spare:
    cmp di, argument_end
    je .done
    ja failed
    cmp byte [di], 0xa5
    jne failed
    inc di
    jmp short check_spare
.done:
    ret

verify:
    cmp cx, 0
    jne failed
    lea ax, [bx+0x82]      ; immediately after CR, possibly 0100h
    cmp si, ax
    jne failed
    lea ax, [bx+argument]  ; omitted leading space balances the added NUL
    cmp di, ax
    jne failed
    call check_spare
    test bx, bx
    jnz .one
    cmp dx, 0
    jne failed
    mov dx, empty_message
    jmp short .guards
.one:
    cmp dx, 1
    jne failed
    mov si, plain
    mov dx, arg_message
    cmp bx, 6
    je .compare
    cmp bx, 126
    jne failed
    mov si, maximum
    mov dx, limit_message
.compare:
    mov di, argument
    mov cx, bx
.next:
    lodsb                  ; independent expected bytes, including NUL
    cmp [di], al
    jne failed
    inc di
    loop .next
.guards:
    cmp byte [argument-1], '['
    jne failed
    cmp byte [argument_end], ']'
    jne failed
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov ah, 0x09
    int 0x21
    ret                    ; through PSP:0000

             db '['
argument     times 126 db 0xa5
argument_end db ']'
plain        db 'Amiga', 0
maximum      times 125 db '0'
             db 0
empty_message db 'STARTUP TAIL EMPTY OK', 13, 10, '$'
arg_message   db 'STARTUP TAIL ARG OK', 13, 10, '$'
limit_message db 'STARTUP TAIL LIMIT OK', 13, 10, '$'
