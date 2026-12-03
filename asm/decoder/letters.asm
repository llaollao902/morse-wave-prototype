; =============================================================================
; letters.asm  --  from measured beep lengths to dots and dashes
; =============================================================================
;
; Syllabus topics used here
;   * Arrays    : an array of 32-bit lengths in, a string out
;   * Arithmetic flags : the carry flag from CMP is added to a character with ADC,
;     which chooses '-' or '.' without a branch
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_beeps_to_pattern

; -----------------------------------------------------------------------------
; size_t mw_beeps_to_pattern(const uint32_t *frames, size_t n, uint32_t dash_at, char *out)
;
;   For each of the n beep lengths (in frames) writes '-' if it is at least
;   `dash_at` frames long, otherwise '.', then a NUL.  Returns n.
;
;   '.' is the character right after '-' (0x2E and 0x2D), so
;       ch = '-' + (length < dash_at)
;   and (length < dash_at) is exactly the carry flag left by CMP.
;
;   C equivalent:   for (i = 0; i < n; i++) out[i] = frames[i] >= dash_at ? '-' : '.';
;                   out[n] = 0;
; -----------------------------------------------------------------------------
mw_beeps_to_pattern:
    MW_ENTER
    mov     edx, edx                    ; dash_at (zero-extend)
    xor     r8d, r8d                    ; i = 0
.next:
    cmp     r8, rsi
    jae     .done
    mov     r9d, [rdi + r8*4]           ; frames[i]
    mov     al, '-'
    cmp     r9d, edx                    ; CF = (frames[i] < dash_at)
    adc     al, 0                       ; '-' + CF   ->  '.' when shorter
    mov     [rcx + r8], al
    inc     r8
    jmp     .next
.done:
    mov     byte [rcx + r8], 0
    mov     rax, rsi
    MW_LEAVE

MW_NOEXEC_STACK
