cpu 8086
bits 16
org 0x100

destination equ 0x3579
output      equ 0x0600

entry:
    ; Move both the unpacker and its stream out of the way, last byte first.
    mov si, block_end - 1
    mov di, destination + (block_end - unpack) - 1
    mov cx, block_end - unpack
    std
    rep movsb
    cld
    mov ax, entry
    push ax
    jmp near destination

unpack:
    call .here
.here:
    pop ax
    cmp ax, destination + (.here - unpack)
    jne .failed

    ; A byte count followed by literal code replaces the original entry.
    mov si, destination + (stream - unpack)
    mov di, entry
    xor ax, ax
    lodsb
    mov cx, ax
    rep movsb
    cmp si, destination + (match - unpack)
    jne .failed

    ; Turn the high-byte-first target into a relative CALL operand at 0101h.
    mov bx, [entry + 1]
    xchg bl, bh
    sub bx, entry + (after_call - payload)
    mov [entry + 1], bx
    cmp word [entry + 1], emit - after_call
    jne .failed

    mov cx, 1
    mov ax, 0x8000
    add ax, ax              ; seed carry before the odd word load
    lodsw
    adc ax, ax              ; AX=1, CF=1
    not ax                  ; distance -2, still CF=1
    adc cx, cx              ; CX=3, CF=0
    adc cx, byte 1          ; match length 4

    mov di, output
    mov dl, 0xa5
    mov [di + 8], dl        ; guard the end of the generated line
    movsb
    movsb
    push si                 ; resume at CRLF after the overlapping match
    mov si, di
    add si, ax
    rep movsb
    cmp cx, 0
    jne .failed
    cmp si, output + 4
    jne .failed
    pop si
    movsb
    movsb
    cmp di, output + 8
    jne .failed
    cmp byte [di], 0xa5
    jne .failed
    ret                     ; run the rewritten entry at 0100h
.failed:
    mov ax, 0x4c01
    int 0x21

stream:
    db match - payload
payload:
    db 0xe8, target >> 8, target & 0xff
after_call:
    ret                     ; initial stack word returns to the PSP
emit:
    cmp sp, 0xfffc
    jne .failed
    mov bp, sp
    cmp word [bp], entry + (after_call - payload)
    jne .failed
    mov bx, 1
    mov dx, output
    mov cx, 8
    mov ah, 0x40
    int 0x21
    jc .failed
    cmp ax, cx
    jne .failed
    ret
.failed:
    mov ax, 0x4c01
    int 0x21

target equ 0x100 + (emit - payload)
    ; An even offset from the odd relocation base keeps LODSW odd.
    times (($ - unpack) & 1) db 0
match:
    dw 0x8000
    db 'AB', 13, 10
block_end:
