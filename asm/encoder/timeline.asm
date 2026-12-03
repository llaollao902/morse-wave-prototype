; =============================================================================
; timeline.asm  --  Morse notation -> list of beeps and silences
; =============================================================================
;
; Syllabus topics used here
;   * Arrays   : the result is an array of 8-byte records (tone flag, length)
;   * Strings  : the notation (".- -... / .") is walked character by character
;   * Control  : a compare chain acts as a switch statement
;   * Numbers  : lengths are in "units" (dot = 1, dash = 3, gaps 1 / 3 / 7)
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_notation_to_runs
MW_GLOBAL mw_runs_total_units

; typedef struct { uint32_t tone; uint32_t units; } mw_run_t;     (8 bytes)

; -----------------------------------------------------------------------------
; size_t mw_notation_to_runs(const char *notation, mw_run_t *runs, size_t *beeps)
;
;   Turns the notation into the beeps (tone = 1) and the silences between them
;   (tone = 0) in the standard Morse timing:
;       '.' beep of 1 unit     '-' beep of 3 units
;       silence between the beeps of a letter:   1 unit
;       a ' ' (between letters) makes the next silence 3 units
;       a '/' (between words)   makes the next silence 7 units
;   A silence is written only when a beep follows it, so leading and trailing
;   separators produce nothing.  `runs` must have room for 2 * strlen(notation)
;   records.  *beeps (optional) receives the number of beeps.  Returns the
;   number of records written.
;
;   Registers:  R8 = records written   R9 = beeps   R10 = have_beep
;               R11 = length of the NEXT silence in units   RCX = beeps pointer
;
;   C equivalent:
;       gap = 1;
;       for (; *s; s++) {
;           switch (*s) {
;           case '.': case '-':
;               units = (*s == '.') ? 1 : 3;
;               if (have_beep) runs[k++] = (run){0, gap};
;               runs[k++] = (run){1, units};
;               have_beep = 1;  beeps++;  gap = 1;
;               break;
;           case ' ': if (gap < 3) gap = 3;  break;
;           case '/': gap = 7;  break;
;           default:  break;
;           }
;       }
; -----------------------------------------------------------------------------
mw_notation_to_runs:
    MW_ENTER
    mov     rcx, rdx                    ; keep the beeps pointer (RDX is reused below)
    xor     r8d, r8d
    xor     r9d, r9d
    xor     r10d, r10d
    mov     r11d, 1
.next:
    movzx   eax, byte [rdi]
    test    eax, eax
    jz      .done
    inc     rdi
    cmp     eax, '.'                    ; the "switch"
    je      .dot
    cmp     eax, '-'
    je      .dash
    cmp     eax, ' '
    je      .space
    cmp     eax, '/'
    je      .slash
    jmp     .next                       ; default: ignore the character
.dot:
    mov     edx, 1
    jmp     .beep
.dash:
    mov     edx, 3
.beep:
    test    r10d, r10d                  ; if (have_beep) write the silence first
    jz      .tone
    mov     dword [rsi + r8*8], 0       ; runs[k].tone  = 0
    mov     [rsi + r8*8 + 4], r11d      ; runs[k].units = gap
    inc     r8
.tone:
    mov     dword [rsi + r8*8], 1       ; runs[k].tone  = 1
    mov     [rsi + r8*8 + 4], edx       ; runs[k].units = 1 or 3
    inc     r8
    inc     r9
    mov     r10d, 1
    mov     r11d, 1
    jmp     .next
.space:
    cmp     r11d, 3                     ; gap = max(gap, 3)
    jae     .next
    mov     r11d, 3
    jmp     .next
.slash:
    mov     r11d, 7
    jmp     .next
.done:
    test    rcx, rcx
    jz      .ret
    mov     [rcx], r9                   ; *beeps = beeps
.ret:
    mov     rax, r8
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_runs_total_units(const mw_run_t *runs, size_t n)
;   Sum of the `units` fields of n records (an array walked with a scaled index).
; -----------------------------------------------------------------------------
mw_runs_total_units:
    MW_ENTER
    xor     eax, eax
    xor     ecx, ecx
.sum:
    cmp     rcx, rsi                    ; for (i = 0; i < n; i++)
    jae     .out
    mov     edx, [rdi + rcx*8 + 4]      ;     total += runs[i].units
    add     rax, rdx
    inc     rcx
    jmp     .sum
.out:
    MW_LEAVE

MW_NOEXEC_STACK
