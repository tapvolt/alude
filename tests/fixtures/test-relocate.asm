cpu 8086
bits 16
org 0x100

destination equ 0x3579

; Move the routine and its message well past EOF, then execute the copy.
    cld
    mov si, routine
    mov di, destination
    mov cx, routine_end - routine
    rep movsb
    jmp near destination

routine:
    ; Check the actual return IP so falling through to the source cannot pass.
    call here
here:
    pop ax
    cmp ax, destination + (here - routine)
    jne failed
    mov bx, 1
    mov dx, destination + (message - routine)
    mov cx, routine_end - message
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret                         ; initial stack word returns to PSP:0000h
failed:
    mov ax, 0x4c01
    int 0x21
message: db 'Relocated', 13, 10
routine_end:
