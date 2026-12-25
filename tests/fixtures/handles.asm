cpu 8086
bits 16
org 0x100

; A failed assertion reaches HLT and makes the CLI check fail.
%macro service 1
    mov ah, %1
    int 0x21
    jnc short %%ok
    hlt
%%ok:
%endmacro

%macro require_ax 1
    cmp ax, %1
    je short %%ok
    hlt
%%ok:
%endmacro

; Save redirected input, close 0, then install an alias of opaque handle 2.
    xor bx, bx
    service 0x45
    require_ax 3
    mov si, ax
    service 0x3e
    mov bx, 2
    xor cx, cx
    service 0x46
    xor bx, bx
    mov ah, 0x3f
    int 0x21
    jc short opaque
    hlt
opaque:
    require_ax 6

; The two input aliases share one cursor. Closing one leaves the other live.
    mov bx, si
    service 0x45
    require_ax 4
    mov di, ax
    mov cx, 1
    mov dx, buffer
    service 0x3f
    require_ax 1
    service 0x3e
    mov bx, di
    inc dx
    service 0x3f
    require_ax 1

; Reuse slot 3 for output, replace slot 0, then close the original stdout.
    mov bx, 1
    service 0x45
    require_ax 3
    xor cx, cx
    service 0x46
    service 0x3e
    xor bx, bx
    mov cx, 2
    mov dx, buffer
    service 0x40
    require_ax 2
    ret
buffer: dw 0
