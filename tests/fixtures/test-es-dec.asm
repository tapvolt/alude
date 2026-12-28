cpu 8086
bits 16
org 100h

    mov es, [2ch]
    mov byte [0bd6h], 1     ; ES is one paragraph below DS
    mov byte [0be6h], 55h
    stc
    dec byte [es:0be6h]
    jz matched
failed:
    mov ax, 4c01h
    int 21h
matched:
    jnc failed
    cmp byte [0bd6h], 0
    jne failed
    cmp byte [0be6h], 55h
    jne failed
    mov bp, 0be7h
    mov byte [0bd7h], 80h
    clc
    dec byte [es:bp]
    jno failed
    jc failed
    cmp byte [0bd7h], 7fh
    jne failed
    mov dx, message
    mov ah, 9
    int 21h
    ret
message db 'ES DEC OK',13,10,'$'
