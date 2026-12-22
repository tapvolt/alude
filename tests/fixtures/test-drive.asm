cpu 8086
bits 16
org 0x100

    mov ax, 0x19ff
    stc
    int 0x21
    jnc failed              ; get current drive preserves carry
    cmp ax, 0x1902          ; zero-based C:
    jne failed
    int 0x21
    cmp al, 2
    jne failed

    mov dx, 0xa500          ; DL=0: default drive, DH ignored
    mov si, buffer
    call root
    mov dl, 3               ; explicit C: uses one-based numbering
    call root

    mov dl, 2               ; B: is unavailable, even with a valid buffer
    mov ah, 0x47
    int 0x21
    jnc failed
    cmp ax, 15
    jne failed
    cmp word [si], 0x5aa5
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

root:
    mov ah, 0x47
    stc
    int 0x21
    jc failed
    cmp si, buffer
    jne failed
    cmp word [si], 0x5a00   ; root is empty, not a backslash or a padded string
    jne failed
    mov word [si], 0x5aa5
    ret

failed:
    mov ax, 0x4c01
    int 0x21

buffer db 0xa5
    times 63 db 0x5a
message db 'DRIVE OK', 13, 10, '$'
