cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; one paragraph below DS and SS
    mov di, decoy           ; ES:DI aliases sample, not decoy
    cmp word [es:di], strict word 1
    jno failed              ; 8000h - 1 = 7FFFh
    jc failed
    js failed
    jz failed
    cmp word [di], strict word 1
    jne failed              ; back to DS

    mov ax, 0x0100
    mov bp, decoy+1
    cmp [es:bp-1], ah       ; 00h - 01h borrows
    jnc failed
    jns failed
    cmp [bp-1], ah          ; back to SS
    jne failed
    cmp [es:di], al
    jne failed

    mov bx, di
    cmp al, [es:bx]
    je matched
    jmp failed
matched:
    cmp ah, [es:bp-1]
    jc failed
    je failed
    cmp ax, 0x0100
    jne failed
    cmp word [sample], 0x8000
    jne failed
    cmp word [decoy], 1
    jne failed
    mov bx, decoy - 0x1a
    and byte [es:bx+0x1a], 0xe9
    jnz failed
    or byte [es:bx+0x1a], 0x16
    jz failed
    cmp word [sample], 0x8016
    jne failed
    cmp word [decoy], 1
    jne failed

    mov bx, decoy
    mov ax, 0x8016
    sub ax, [es:bx]         ; 26 2B 07 through ES, not the DS decoy
    jnz failed
    jc failed
    cmp word [sample], 0x8016
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
        db 0
sample  dw 0x8000
        times 14 db 0
decoy   dw 1
message db 'ES CMP OK', 13, 10, '$'
