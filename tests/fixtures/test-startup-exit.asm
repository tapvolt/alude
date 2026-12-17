cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed

    ; Keep the selected status in CL across cleanup and DOS output.
    xor cx, cx
    cmp byte [0x80], 0
    jne with_arg
    cmp byte [0x81], 13
    jne failed
    jmp short save_vectors
with_arg:
    cmp byte [0x80], 2
    jne failed
    cmp byte [0x81], ' '
    jne failed
    cmp byte [0x82], '1'
    jne failed
    cmp byte [0x83], 13
    jne failed
    inc cx

save_vectors:
    mov si, numbers
    mov di, saved
.next:
    mov ax, [si]
    mov ah, 0x35
    int 0x21
    mov [di], bx            ; offset first, then segment
    mov [di+2], es
    add di, 4
    add si, 2
    cmp si, numbers_end
    jne .next

    mov dx, replacement     ; data only, never invoked
    mov ax, 0x2500
    int 0x21
    mov ax, 0x3500
    int 0x21
    cmp bx, replacement
    jne failed
    mov ax, es
    mov dx, cs
    cmp ax, dx
    je cleanup

failed:
    mov ax, 0x4c02
    int 0x21

hook:
    inc dx                  ; count visits to this local near routine
    ret

cleanup:
    cmp word [count], 0
    jne failed
    stc
    dec word [count]
    jnc failed
    jns failed
    jz failed
    cmp word [count], -1
    jne failed
    cmp byte [count-1], '['
    jne failed
    cmp byte [count+2], ']'
    jne failed

    xor dx, dx
    call word [slots]
    call word [slots+2]
    call word [slots+4]
    cmp dx, 3
    jne failed
    cmp sp, bp
    jne failed
    cmp byte [slots-1], '<'
    jne failed
    cmp word [slots], hook
    jne failed
    cmp word [slots+2], hook
    jne failed
    cmp word [slots+4], hook
    jne failed
    cmp byte [slots+6], '>'
    jne failed

    mov si, numbers
    mov di, saved
.restore:
    mov ax, [si]
    mov ah, 0x25
    push ds
    lds dx, [di]            ; AH=25h copies even unmapped F000:00nn
    int 0x21
    pop ds                  ; back to program data before the next read
    add di, 4
    add si, 2
    cmp si, numbers_end
    jne .restore

    ; Query after all restores. Check both the live and saved pairs.
    mov si, numbers
    mov di, saved
.verify:
    mov ax, [si]
    mov ah, 0x35
    int 0x21
    cmp bx, [si]
    jne bad_restore
    cmp [di], bx
    jne bad_restore
    mov ax, es
    cmp ax, 0xf000
    jne bad_restore
    cmp [di+2], ax
    jne bad_restore
    add di, 4
    add si, 2
    cmp si, numbers_end
    jne .verify
    cmp byte [saved-1], '{'
    jne bad_restore
    cmp byte [di], '}'
    jne bad_restore
    cmp sp, bp
    jne bad_restore
    cmp word [bp], 0
    jne bad_restore

    mov dx, message
    mov ah, 0x09
    int 0x21
    mov al, cl              ; AH=09h returned '$' in AL
    mov ah, 0x4c
    int 0x21

bad_restore:
    jmp failed

numbers dw 0, 4, 5, 6
numbers_end:
replacement db '!'
align 2, db 0
       db '['
count  dw 0
       db ']', '<'
slots  dw hook, hook, hook
       db '>', '{'
saved  times 4 dw -1, -1
       db '}'
message db 'STARTUP EXIT OK', 13, 10, '$'
