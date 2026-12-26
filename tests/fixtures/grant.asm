cpu 8086
bits 16
org 0

; A four-paragraph image and two extra paragraphs. Omit the final
; partial paragraph from disk. No fixups or embedded program data.
    db 'MZ'
    dw physical_end + 3, 1, 0, 2
    dw 1, 1, 4, 32
    dw 0, 0, 0, 28, 0
    times 32-($-$$) db 0

    mov si, [2]            ; first free paragraph from the PSP
    mov ax, ds
    add ax, 16+5+1
    cmp si, ax
    jne failed
    mov bx, 1
    mov ah, 0x48
    int 0x21
    jc failed
    cmp ax, si
    jne failed
    mov dx, 0x6100
    mov ax, 0x3700
    int 0x21
    cmp dx, 0x612f
    jne failed
    mov ax, 0x4c00
    int 0x21
failed:
    mov ax, 0x4c07
    int 0x21
    times 96-($-$$) db 0
physical_end:
