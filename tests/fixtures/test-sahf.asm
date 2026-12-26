cpu 8086
bits 16
org 0x100

    xor ax, ax
    stc
    lahf                    ; Save zero, parity and carry in AH.
    mov al, 0x7f
    add al, 1               ; Set overflow and sign, clear zero and carry.
    sahf
    jno failed              ; OF survives the restore.
    jnc failed
    jnz failed
    js failed
    jnp failed
    cmp ax, 0x4780
    jne failed

    mov ah, 0xff
    sahf
    lahf
    cmp ax, 0xd780
    jne failed
    mov ah, 0
    sahf
    lahf
    cmp ax, 0x0280
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'SAHF OK', 13, 10, '$'
