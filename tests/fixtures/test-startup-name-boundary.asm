cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    mov si, bad
    mov bx, refused
    call copy_name
    test dx, dx
    jnz failed
    cmp si, bad + 4         ; no copy, still at the name
    jne failed
    cmp di, bad + 16
    jne failed
    cmp cx, 0
    jne failed
    mov cx, refused_end - buffers
    call verify

    mov si, good
    mov bx, accepted
    call copy_name
    cmp ax, good + 16       ; saved scan endpoint
    jne failed
    cmp dx, 12              ; includes the final NUL
    jne failed
    cmp si, good + 16
    jne failed
    cmp di, accepted + 12
    jne failed
    cmp cx, 0
    jne failed
    mov cx, records_end - buffers
    call verify             ; recheck refusal, both records and byte 17 of each
    cmp sp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

failed:
    mov ax, 0x4c02
    int 0x21

verify:
    cmp sp, 0xfffc          ; only this call above the entry word
    jne failed
    cmp word [bp], 0
    jne failed
    mov si, expected
    mov di, buffers
.next:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .next
    ret

; DS:SI points to a local paragraph, ES:BX to 13 writable bytes plus a spare.
; Return DX bytes copied, zero only for a bounded miss.
copy_name:
    lodsw                   ; empty variable list
    test ax, ax
    jnz failed
    lodsw                   ; one following string
    cmp ax, 1
    jne failed
    mov di, si
    mov cx, 16 - 4
    jcxz failed
    xor al, al
    repne scasb
    jne .miss               ; both scans exhaust CX, only the last match sets ZF
    cmp cx, 0
    jne failed
    mov ax, di
    mov dx, di
    sub dx, si
    cmp dx, 13              ; even an erroneous 13-byte copy would fit
    ja failed
    mov di, bx
    mov cx, dx
    rep movsb
    ret
.miss:
    xor dx, dx
    ret

buffers     db '['
refused     times 14 db 0xa5
            db ']'
refused_end:
            db '<'
accepted    times 14 db 0xa5
            db '>'
bad         db 0, 0, 1, 0, 'C:\EDGE.COM', 'X'
bad_after   db 0
good        db 0, 0, 1, 0, 'C:\EDGE.COM', 0
good_after  db 0x5a
records_end:

expected    db '['
            times 14 db 0xa5
            db ']<C:\EDGE.COM', 0, 0xa5, 0xa5, '>'
            db 0, 0, 1, 0, 'C:\EDGE.COMX', 0
            db 0, 0, 1, 0, 'C:\EDGE.COM', 0, 0x5a
message     db 'STARTUP NAME BOUNDARY OK', 13, 10, '$'
