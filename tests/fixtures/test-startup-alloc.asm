cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld
    mov bx, pool_end

    mov cx, 2
    call reserve
    jc failed
    test dx, dx
    jnz failed
    cmp ax, pool
    jne failed
    mov di, ax
    mov ax, 'AB'
    mov [di], ax
    mov si, partial
    call check

    mov cx, 0xffff          ; low word alone would fit
    call reserve
    jnc failed
    cmp dx, 1
    jne failed
    cmp ax, pool + 1
    jne failed
    mov si, partial
    call check

    mov cx, 0x8000          ; no carry, but a signed limit check would pass
    call reserve
    jnc failed
    test dx, dx
    jnz failed
    cmp ax, pool + 2 + 0x8000
    jne failed
    mov si, partial
    call check

    mov cx, 7               ; one byte too many
    call reserve
    jnc failed
    test dx, dx
    jnz failed
    cmp ax, pool_end + 1
    jne failed
    mov si, partial
    call check
    jmp short exact_fit

failed:
    mov ax, 0x4c02
    int 0x21

exact_fit:
    mov cx, 6
    call reserve
    jc failed
    test dx, dx
    jnz failed
    cmp ax, pool + 2
    jne failed
    mov di, ax
    mov al, 'C'
    mov cx, 6
.fill:
    stosb
    inc al
    loop .fill
    mov si, full
    call check

    mov cx, 1               ; no space left
    call reserve
    jnc failed
    test dx, dx
    jnz failed
    cmp ax, pool_end + 1
    jne failed
    mov si, full
    call check

    cmp sp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

; Compare both guarded objects after each request, before any retry.
check:
    cmp sp, 0xfffc          ; only this call above the entry word
    jne failed
    cmp word [bp], 0
    jne failed
    mov di, state
    mov cx, state_end - state
.next:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .next
    ret

; CX bytes, BX exclusive limit. Return CF clear and the old DS offset
; on fit, or CF set and the rejected candidate still in DX:AX.
reserve:
    xor dx, dx
    mov ax, [cursor]
    add ax, cx
    adc dx, byte 0
    test dx, dx             ; ADC consumed the carry from ADD
    jnz .refuse
    cmp bx, ax
    jb .refuse
    xchg ax, [cursor]       ; preserves clear CF, including on equality
    ret
.refuse:
    stc
    ret

align 2, db 0
state     db '['
cursor    dw pool
          db ']', '<'
pool      times 8 db 0xa5
pool_end  db '>'
state_end:

partial   db '['
          dw pool + 2
          db ']<AB'
          times 6 db 0xa5
          db '>'
full      db '['
          dw pool_end
          db ']<ABCDEFGH>'
message   db 'STARTUP ALLOC OK', 13, 10, '$'
