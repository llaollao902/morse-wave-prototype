; =============================================================================
; abi_probe.asm -- test helper that verifies the ABI contract of the MorseWave
; assembly routines.
;
;   void mw_abi_probe(abi_call_t *c)
;
;   typedef struct { void *fn; uint64_t a1,a2,a3,a4; uint64_t ret; uint64_t violated; } abi_call_t;
;
; It loads canary values into every callee-saved general register, calls
; fn(a1,a2,a3,a4) using the NATIVE calling convention, then checks that every
; canary survived.  c->ret receives RAX; c->violated is a bit mask of the
; registers that were corrupted:
;     bit0 RBX  bit1 RBP  bit2 R12  bit3 R13  bit4 R14  bit5 R15
;     (Windows only)  bit6 RDI  bit7 RSI
; =============================================================================

default rel

%define C_FN   0
%define C_A1   8
%define C_A2   16
%define C_A3   24
%define C_A4   32
%define C_RET  40
%define C_VIOL 48

%define K_RBX 0x1111111111111111
%define K_RBP 0x2222222222222222
%define K_R12 0x3333333333333333
%define K_R13 0x4444444444444444
%define K_R14 0x5555555555555555
%define K_R15 0x6666666666666666
%define K_RDI 0x7777777777777777
%define K_RSI 0x8888888888888888

section .text
global mw_abi_probe
%ifidn __OUTPUT_FORMAT__, elf64
global mw_abi_probe:function
%endif

; CHECK reg, canary, bit  : if reg != canary, set bit in rax
%macro CHECK 3
    mov     r10, %2
    cmp     %1, r10
    je      %%ok
    or      rax, (1 << %3)
%%ok:
%endmacro

mw_abi_probe:
    push    rbx
    push    rbp
    push    r12
    push    r13
    push    r14
    push    r15
%ifidn __OUTPUT_FORMAT__, win64
    push    rdi
    push    rsi
    ; 8 pushes + return address = 72 bytes -> rsp = 8 (mod 16); reserve
    ; 32 bytes shadow + 8 slot for the struct pointer + 16 padding (keeps rsp 16-byte aligned at the call)
    sub     rsp, 56
    mov     [rsp + 32], rcx                 ; save struct pointer
    mov     r11, rcx
%else
    ; 6 pushes + return address = 56 bytes -> rsp = 8 (mod 16)
    sub     rsp, 24
    mov     [rsp], rdi                      ; save struct pointer
    mov     r11, rdi
%endif

    mov     rbx, K_RBX
    mov     rbp, K_RBP
    mov     r12, K_R12
    mov     r13, K_R13
    mov     r14, K_R14
    mov     r15, K_R15
%ifidn __OUTPUT_FORMAT__, win64
    mov     rdi, K_RDI
    mov     rsi, K_RSI
    mov     rax, [r11 + C_FN]
    mov     rcx, [r11 + C_A1]
    mov     rdx, [r11 + C_A2]
    mov     r8,  [r11 + C_A3]
    mov     r9,  [r11 + C_A4]
    call    rax
    mov     rcx, [rsp + 32]
%else
    mov     rax, [r11 + C_FN]
    mov     rsi, [r11 + C_A2]
    mov     rdx, [r11 + C_A3]
    mov     rcx, [r11 + C_A4]
    mov     rdi, [r11 + C_A1]
    call    rax
    mov     rcx, [rsp]
%endif
    mov     r9, rax                         ; r9 = function result
    mov     [rcx + C_RET], r9
    xor     eax, eax                        ; violation mask
    CHECK   rbx, K_RBX, 0
    CHECK   rbp, K_RBP, 1
    CHECK   r12, K_R12, 2
    CHECK   r13, K_R13, 3
    CHECK   r14, K_R14, 4
    CHECK   r15, K_R15, 5
%ifidn __OUTPUT_FORMAT__, win64
    CHECK   rdi, K_RDI, 6
    CHECK   rsi, K_RSI, 7
%endif
    mov     [rcx + C_VIOL], rax

%ifidn __OUTPUT_FORMAT__, win64
    add     rsp, 56
    pop     rsi
    pop     rdi
%else
    add     rsp, 24
%endif
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rbp
    pop     rbx
    ret

%ifidn __OUTPUT_FORMAT__, elf64
section .note.GNU-stack noalloc noexec nowrite progbits
%endif
