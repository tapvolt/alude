cpu 8086
bits 16
org 0x100

; Invalid handles take precedence over both invalid and empty buffers.
    mov dx, 0xffff
    mov cx, 2
    mov bx, 0x0101      ; BL alone looks like stdout
    cmp bx, bx          ; CF clear, ZF set
    mov ah, 0x40
    int 0x21
    jnc failed
    jnz failed
    cmp ax, 6
    jne failed
    mov bx, 2
    xor cx, cx
    mov ah, 0x40
    int 0x21
    jnc failed
    cmp ax, 6
    jne failed

; A successful empty write must clear CF without changing SF or ZF.
    mov bx, 1
    cmp cx, 1
    mov ah, 0x40
    int 0x21
    jc failed
    jns failed
    jz failed
    cmp ax, 0
    jne failed
    cmp dx, 0xffff
    jne failed

; Replace the high byte of the return word: exit with 4Ch, not RET.
    inc cx              ; same handle and offset, now one byte
    mov si, dx
    mov al, '!'
    mov [si], al
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, 1
    jne failed

; Odd start and a full 16-bit count ending exactly at 10000h.
    mov dx, 0xfeff
    mov cx, 257
    cmp cx, dx          ; set CF before a nonempty write
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, 257
    jne failed
    cmp cx, 257
    jne failed
    cmp dx, 0xfeff
    jne failed

    mov dx, payload
    mov cx, 4
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, 4
    jne failed
    mov ax, 0x4c00
    int 0x21

failed:
    mov ax, 0x4c01
    int 0x21

payload: db 'A', 0, '$', 'B', 'X' ; sentinel outside the count
