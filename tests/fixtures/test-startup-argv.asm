cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    xor dx, dx              ; count completed strings, including the name

    mov es, [0x2c]          ; DS stays on the PSP and local data
    mov ax, es
    cmp ax, 0x01ff
    jne failed
    xor di, di
    mov cx, 16              ; ES:0010 aliases PSP:0000
.scan:
    jcxz failed
    xor al, al
    repne scasb
    jne failed
    jcxz failed
    mov si, di
    es lodsb
    dec cx
    mov di, si
    test al, al
    jnz .scan               ; nonzero lookahead starts another variable
    cmp cx, 2
    jb failed
    es lodsb
    cmp al, 1
    jne failed
    es lodsb
    test al, al
    jnz failed
    sub cx, 2

    mov di, path
    mov bx, di
.name:
    cmp cx, 1               ; never read the pad, even if the NUL is missing
    jbe failed
    cmp di, path_end
    jae failed
    es lodsb
    dec cx
    mov [di], al            ; DS, not the environment in ES
    inc di
    test al, al
    jnz .name
    cmp si, 15
    jne failed
    cmp cx, 1
    jne failed
    cmp di, path + 11
    jne failed
    mov [argv], bx
    inc dx
    jmp short tail

failed:
    mov ax, 0x4c02
    int 0x21

tail:
    mov ax, ds
    mov es, ax              ; STOSB now writes to the local copy
    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    ja failed
    mov si, 0x81
    mov bp, si
    add bp, cx              ; only uncounted byte: CR at or below 00FFh
    jcxz failed
    lodsb
    dec cx
    cmp al, ' '
    jne failed
    jcxz failed             ; one nonempty plain word required
    mov di, argument
    mov bx, di
.word:
    cmp di, argument_end - 1
    jae failed              ; reserve a byte for NUL
    lodsb
    cmp al, ' '
    jbe failed
    cmp al, '"'
    je failed
    stosb
    loop .word
    cmp si, bp
    jne failed
    lodsb
    cmp al, 13
    jne failed
    cmp di, argument_end
    jae failed
    xor al, al
    stosb
    cmp si, 0x88
    jne failed
    cmp cx, 0
    jne failed
    cmp di, argument + 6
    jne failed
    mov [argv+2], bx
    inc dx
    cmp word [argv+4], 0xa5a5
    jne failed
    mov [argv+4], cx        ; zero sentinel after the two near offsets

    ; Synthetic handoff: table first, count closest to the return IP.
    mov bx, argv
    push bx
    push dx
    xor bx, bx              ; callee must recover the table from the stack
    xor dx, dx              ; only the callee sets the success marker
    call verify
after_verify:
    cmp sp, 0xfffa
    jne bad_frame
    cmp dx, 1
    jne bad_frame
    pop cx
    pop bx
    cmp cx, 2
    jne bad_frame
    cmp bx, argv
    jne bad_frame
    mov bp, sp
    cmp bp, 0xfffe
    jne bad_frame
    cmp word [bp], 0
    jne bad_frame
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

; Compare exactly CX bytes including NUL, then both untouched spare bytes.
compare:
    lodsb
    cmp [di], al
    jne bad_frame
    inc di
    loop compare
    cmp word [si], 0xa5a5
    jne bad_frame
    ret

bad_frame:
    jmp failed

verify:
    mov bp, sp
    cmp bp, 0xfff8
    jne bad_frame
    cmp word [bp], after_verify
    jne bad_frame
    cmp word [bp+2], 2
    jne bad_frame
    cmp word [bp+6], 0
    jne bad_frame
    mov bx, [bp+4]
    cmp bx, argv
    jne bad_frame
    cmp byte [bx-1], '{'
    jne bad_frame
    cmp word [bx+4], 0
    jne bad_frame
    cmp byte [bx+6], '}'
    jne bad_frame

    mov si, [bx]
    cmp si, path
    jne bad_frame
    cmp byte [si-1], '['
    jne bad_frame
    mov di, expected_path
    mov cx, 11
    call compare
    cmp byte [si+2], ']'
    jne bad_frame
    mov si, [bx+2]
    cmp si, argument
    jne bad_frame
    cmp byte [si-1], '<'
    jne bad_frame
    mov di, expected_arg
    mov cx, 6
    call compare
    cmp byte [si+2], '>'
    jne bad_frame
    mov dx, 1
    ret

             db '['
path         times 13 db 0xa5
path_end     db ']', '<'
argument     times 8 db 0xa5
argument_end db '>', '{'
argv         times 3 dw 0xa5a5
             db '}'
expected_path db 'C:\APP.COM', 0
expected_arg  db 'Amiga', 0
message       db 'STARTUP ARGV OK', 13, 10, '$'
