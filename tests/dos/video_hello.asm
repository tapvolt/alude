cpu 8086
bits 16
org 100h
mov ax,0e48h
int 10h
mov al,'i'
int 10h
mov al,13
int 10h
mov al,10
int 10h
ret
