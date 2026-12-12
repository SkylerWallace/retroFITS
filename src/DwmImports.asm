; Windows D3D9 imports four private DWM entry points by ordinal. They have
; no SDK prototypes. Keep the x64 integer arguments and caller's stack intact.
EXTERN ResolveDwmOrdinal:PROC
.code
DwmOrdinal MACRO entry, number
LOCAL unavailable
entry PROC FRAME
    sub rsp, 48h
    .allocstack 48h
    .endprolog
    mov [rsp+20h], rcx
    mov [rsp+28h], rdx
    mov [rsp+30h], r8
    mov [rsp+38h], r9
    mov ecx, number
    call ResolveDwmOrdinal
    test rax, rax
    jz unavailable
    mov rcx, [rsp+20h]
    mov rdx, [rsp+28h]
    mov r8,  [rsp+30h]
    mov r9,  [rsp+38h]
    add rsp, 48h
    jmp rax
unavailable:
    xor eax, eax
    add rsp, 48h
    ret
entry ENDP
ENDM

DwmOrdinal Dwm100, 100
DwmOrdinal Dwm128, 128
DwmOrdinal Dwm136, 136
DwmOrdinal Dwm137, 137
END
