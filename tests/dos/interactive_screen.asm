; Original screen probe. The arrows move within rows 1..24. Type to
; draw a trail. Escape exits. No writes to redirected stdout.
cpu 8086
bits 16
org 100h

    mov ax, 0003h
    int 10h
    xor dx, dx
    mov si, banner
title:
    mov al, [si]
    or al, al
    jz ready
    mov bl, 1fh
    call draw
    inc si
    inc dl
    jmp title
ready:
    mov dx, 0c28h
paint:
    mov al, [ink]
    mov bl, 2fh
    call draw
read_key:
    xor ah, ah
    int 16h
    cmp al, 27
    je done
    or al, al
    jz arrow
    cmp al, 32
    jb read_key
    cmp al, 126
    ja read_key
    mov [ink], al
    jmp paint
arrow:
    cmp ah, 48h
    je up
    cmp ah, 50h
    je down
    cmp ah, 4bh
    je left
    cmp ah, 4dh
    jne read_key
    cmp dl, 79
    je read_key
    inc dl
    jmp paint
up:
    cmp dh, 1
    je read_key
    dec dh
    jmp paint
down:
    cmp dh, 24
    je read_key
    inc dh
    jmp paint
left:
    or dl, dl
    jz read_key
    dec dl
    jmp paint
done:
    mov ax, 4c00h
    int 21h

; Position the page-zero cursor and stamp AL using BL as the attribute.
draw:
    push ax
    xor bh, bh
    mov ah, 02h
    int 10h
    pop ax
    mov ah, 09h
    mov cx, 1
    int 10h
    ret
ink db '@'
banner db 'ALUDE   Arrows: move   Type: draw   Esc: quit',0
