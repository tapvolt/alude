cpu 8086
bits 16
org 0x100

    mov es,[0x2c]       ; Environment starts one paragraph below the PSP.
    mov si,decoy
    mov cx,0
    cld
    stc
    es lodsw
    mov dx,ax
    es lodsw
    jnc failed
    cmp dx,0x0019
    jne failed
    cmp ax,0x25e3
    jne failed
    cmp si,decoy+4
    jne failed
    lodsw
    cmp ax,0x1234
    jne failed

    std
    mov si,decoy+2
    es lodsw
    mov dx,ax
    es lodsw
    cld
    cmp dx,0x25e3
    jne failed
    cmp ax,0x0019
    jne failed
    cmp si,decoy-2
    jne failed
    jcxz passed
failed:
    mov ax,0x4c01
    int 0x21
passed:
    mov dx,message
    mov ah,9
    int 0x21
    ret

message db 'ES LODSW OK',13,10,'$'
align 2, db 0
    db '['
sample dw 0x0019,0x25e3
    times 12 db 0
decoy dw 0xaaaa,0xbbbb,0x1234
