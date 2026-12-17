cpu 8086
bits 16
org 0x100

bss_start equ 0x3568
bss_end   equ 0x8236        ; exclusive: first heap byte
bss_size  equ bss_end - bss_start
marker    equ 0xa55a

    mov [entry_ss], ss
    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    mov ax, [bp]
    test ax, ax
    jnz failed
    mov [return_ip], ax

    mov dx, [2]             ; keep the launch end across resize and clear
    mov si, dx
    mov ax, es              ; PSP
    sub si, ax              ; launch paragraphs, excluding the environment
    jc failed
    mov cl, 4
    mov ax, bss_end + 0x1000
    shr ax, cl
    inc ax
    cmp ax, 0x0924          ; minimum, not the resize request
    jne failed
    mov bx, 0x1000          ; synthetic 64 KiB request at every launch size
    cmp si, bx
    jb failed
    mov ah, 0x4a
    stc
    int 0x21
    jc failed
    cmp [2], dx
    jne failed
    cmp cl, 4
    jne failed
    cmp bx, 0x1000
    jne failed
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed

    mov ax, bx
    shl ax, cl              ; 64 KiB wraps to offset zero
    jnc failed
    jnz failed
    mov si, ds
    cli
    mov ss, si
    mov sp, ax
    sti
    mov ax, ss
    cmp ax, si
    jne failed
    test sp, sp
    jnz failed
    mov ax, marker
    push ax                 ; same SS: overwrites the entry return word
    cmp sp, bp
    jne failed
    cmp word [bp], marker
    je seed

failed:
    mov ax, 0x4c01
    int 0x21

seed:
    mov bx, '[]'
    mov [bss_start - 1], bl
    mov [bss_end], bh
    cld
    mov al, 0xcc
    mov di, bss_start
    mov cx, bss_size
    rep stosb

    ; The loader zeroes past EOF. Prove every byte changed before clearing.
    mov si, bss_start
    mov cx, bss_size
.check_seed:
    lodsb
    cmp al, 0xcc
    jne failed
    loop .check_seed
    cmp si, bss_end
    jne failed

    xor al, al
    mov di, bss_start
    mov cx, bss_size
    rep stosb
    test cx, cx
    jnz failed
    cmp di, bss_end
    jne failed
    cmp byte [bss_start - 1], '['
    jne failed
    cmp byte [bss_end], ']'
    jne failed
    mov si, bss_start
    mov cx, bss_size
.check_clear:
    lodsb
    test al, al
    jnz failed
    loop .check_clear
    cmp si, bss_end
    jne failed

    cmp word [bp], marker
    jne failed
    pop ax
    cmp ax, marker
    jne failed
    test sp, sp
    jnz failed
    mov ax, [return_ip]
    mov [bp], ax            ; POP advanced SP but left the marker in memory
    cli
    mov ss, [entry_ss]
    mov sp, bp
    sti
    mov ax, ss
    cmp ax, [entry_ss]
    jne restore_failed
    cmp sp, 0xfffe
    jne restore_failed
    cmp word [bp], 0
    jne restore_failed
    cmp [2], dx
    jne restore_failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP's INT 20h

restore_failed:
    mov ax, 0x4c02
    int 0x21

entry_ss  dw 0
return_ip dw 0xffff
message   db 'STARTUP OK', 13, 10, '$'
