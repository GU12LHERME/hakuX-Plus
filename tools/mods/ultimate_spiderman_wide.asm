; Ultimate Spider-Man (41560035.1): camera Hor+ 16:9, codigo na pagina do cabecalho
bits 32
org 0x10B00
FOV equ 0x5153EC
ZOOM equ 0x4C07A8
ASPECT equ 0x4C07A4
IGNZOOM equ 0x501EC4
entry:
    push dword [FOV]
    push dword [ZOOM]
    push dword [ASPECT]
    fld dword [ASPECT]
    fmul dword [k]
    fstp dword [ASPECT]
    fld dword [FOV]
    cmp byte [IGNZOOM], 0
    jne .nz
    fmul dword [ZOOM]
.nz: fmul dword [half]
    fptan
    fstp st0
    fmul dword [k]
    fld1
    fpatan
    fadd st0, st0
    fstp dword [FOV]
    mov dword [ZOOM], 0x3F800000
    call body
    pop dword [ASPECT]
    pop dword [ZOOM]
    pop dword [FOV]
    ret
body:
    push ebp
    mov ebp, esp
    and esp, 0xFFFFFFF0
    jmp 0x13F296
align 4
k: dd 1.33333333
half: dd 0.5
