cpu 8086
bits 16
org 0x100

; Synthetic argv: BX advances through near offsets, DX counts completed strings.
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    mov bx, argv
    xor dx, dx

    mov es, [0x2c]          ; DS stays on the PSP and local storage
    mov ax, es
    cmp ax, 0x01ff
    jne failed
    xor si, si
    es lodsb                ; empty list, then one following string
    test al, al
    jnz failed
    es lodsb
    test al, al
    jnz failed
    es lodsb
    cmp al, 1
    jne failed
    es lodsb
    test al, al
    jnz failed
    mov di, path
    call start_string
.name:
    cmp si, 15              ; exclude the pad and the PSP alias at 0010h
    jae failed
    cmp di, path_spare
    jae failed
    es lodsb
    mov [di], al
    inc di
    test al, al
    jnz .name
    cmp si, 15
    jne failed
    cmp di, path_spare
    jne failed
    inc dx
    mov ax, ds
    mov es, ax              ; STOSB now writes to the COM segment
    jmp short tail

failed:
    mov ax, 0x4c02
    int 0x21

start_string:
    cmp bx, argv_end - 2    ; reserve the last word for the sentinel
    jae failed
    mov [bx], di
    add bx, 2
    ret

append:
    cmp di, args_spare
    jae failed
    stosb
    ret

; Copy one nonempty word. Return the consumed delimiter, or AL=0 at end.
copy_word:
    push bx
    mov bx, di
.next:
    jcxz .end
    es lodsb
    dec cx
    cmp al, ' '
    jb failed
    je .done
    cmp al, '"'
    je .done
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

tail:
    xor cx, cx
    mov cl, [0x80]
    cmp cx, 126
    ja failed
    mov si, 0x81
    mov bp, si
    add bp, cx              ; uncounted CR at or below 00FFh
    jcxz failed
    es lodsb
    dec cx
    cmp al, ' '
    jne failed
    jcxz failed
    xor ah, ah
    cmp byte [si], '"'
    jne .first
    inc ah                  ; only an opening quote sets the mode
    inc si
    dec cx
.first:
    mov [quoted], ah        ; keep the mode separate from the stacked count
    mov di, args
    call start_string
    call copy_word
    cmp al, ' '
    jne bad_tail
    test ah, ah
    jnz .keep_space
    xor al, al              ; plain separator terminates argv[1]
    call append
    inc dx
    call start_string       ; argv[2] starts just past that NUL
    jmp short .second
.keep_space:
    call append
.second:
    call copy_word
    test ah, ah
    jz .plain
    cmp al, '"'
    jne bad_tail
    jmp short .end
.plain:
    test al, al             ; no delimiter after the second plain word
    jnz bad_tail
.end:
    cmp cx, 0               ; nothing may follow the closing quote
    jne bad_tail
    cmp si, bp
    jne bad_tail
    es lodsb                ; only uncounted read
    cmp al, 13
    jne bad_tail
    test ah, ah
    jnz .quoted_end
    cmp si, 0x8b
    jne bad_tail
    jmp short .terminate
.quoted_end:
    cmp si, 0x8d
    jne bad_tail
.terminate:
    xor al, al
    call append
    inc dx
    cmp di, args_spare
    jne bad_tail
    cmp bx, argv_end - 2
    ja bad_tail
    mov [bx], cx            ; explicit zero word after the last offset
    jmp short handoff

bad_tail:
    jmp failed

handoff:
    mov bx, argv
    push bx
    push dx
    xor bx, bx
    xor dx, dx
    call verify
after_verify:
    cmp sp, 0xfffa
    jne bad_frame
    cmp ax, 0x1234
    jne bad_frame
    pop cx
    pop bx
    cmp cx, dx              ; count checked by the callee
    jne bad_frame
    cmp bx, argv
    jne bad_frame
    mov bp, sp
    cmp bp, 0xfffe
    jne bad_frame
    cmp word [bp], 0
    jne bad_frame
    mov dx, three_message
    cmp cx, 3
    je .print
    mov dx, two_message
.print:
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

; DS:SI comes from the checked table. Compare CX bytes including the NUL.
compare:
    lodsb
    cmp [di], al
    jne bad_frame
    inc di
    loop compare
    ret

bad_frame:
    jmp failed

verify:
    mov bp, sp
    cmp bp, 0xfff8
    jne bad_frame
    cmp word [bp], after_verify
    jne bad_frame
    cmp word [bp+6], 0
    jne bad_frame
    mov dx, [bp+2]
    mov bx, [bp+4]
    cmp bx, argv
    jne bad_frame
    cmp byte [quoted], 1
    je .quoted
    cmp dx, 3
    jne bad_frame
    cmp word [bx+6], 0
    jne bad_frame
    jmp short .table
.quoted:
    cmp dx, 2
    jne bad_frame
    cmp word [bx+4], 0
    jne bad_frame
    cmp word [bx+6], 0xa5a5
    jne bad_frame
.table:
    cmp byte [bx-1], '{'
    jne bad_frame
    cmp byte [bx+8], '}'
    jne bad_frame
    mov si, [bx]
    cmp si, path
    jne bad_frame
    cmp byte [si-1], '['
    jne bad_frame
    mov di, expected_path
    mov cx, 11
    call compare
    cmp byte [si], 0xa5
    jne bad_string
    cmp byte [si+1], ']'
    jne bad_string
    mov si, [bx+2]
    cmp si, args
    jne bad_string
    cmp byte [si-1], '<'
    jne bad_string
    cmp dx, 2
    je .pair
    mov di, expected_first
    mov cx, 6
    call compare
    xor si, si              ; don't inherit the previous loop's end offset
    mov si, [bx+4]
    cmp si, args + 6
    jne bad_string
    mov di, expected_second
    mov cx, 3
    call compare
    jmp short .spare
.pair:
    mov di, expected_pair
    mov cx, 9
    call compare
.spare:
    cmp byte [si], 0xa5
    jne bad_string
    cmp byte [si+1], '>'
    jne bad_string
    mov ax, 0x1234
    ret

bad_string:
    jmp failed

                db '['
path            times 11 db 0xa5
path_spare      db 0xa5, ']', '<'
args            times 9 db 0xa5
args_spare      db 0xa5, '>', '{'
argv            times 4 dw 0xa5a5
argv_end        db '}'
quoted          db 0
expected_path   db 'C:\APP.COM', 0
expected_first  db 'Amiga', 0
expected_second db 'OS', 0
expected_pair   db 'Amiga OS', 0
three_message   db 'STARTUP QUOTED ARGV THREE OK', 13, 10, '$'
two_message     db 'STARTUP QUOTED ARGV TWO OK', 13, 10, '$'
