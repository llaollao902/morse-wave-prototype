; =============================================================================
; text.asm  --  text -> Morse notation  (the first step of the encoder)
; =============================================================================
;
; Syllabus topics used here
;   * Control structures : while loop over the string, if / else-if chains, break,
;     with the C equivalent written beside each construct
;   * Strings            : scanning a NUL-terminated string byte by byte, copying a
;     string with REP MOVSB, measuring a string
;   * Boolean operations : the flags register keeps two yes/no facts in two bits
;   * Multi-module       : the table lookup is done by mw_morse_pattern_i, which
;     lives in morse_table.asm
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_morse_encode_asm
extern mw_morse_pattern_i

; flag bits kept in R15
%define F_HAVE_LETTER 1             ; at least one letter has been written
%define F_WORD_GAP    2             ; white space was seen since the last letter

; -----------------------------------------------------------------------------
; size_t mw_morse_encode_asm(const char *text, char *out, size_t cap, size_t *skipped)
;
;   Converts text to Morse notation: the letters of a word are separated by one
;   space, words by " / ":      "SOS HI"  ->  "... --- ... / .... .."
;   Characters without Morse code are counted in *skipped (if not NULL) and left
;   out.  The result is NUL-terminated and never longer than cap-1 characters; if
;   it would not fit, the conversion stops.  Returns the length of the notation.
;   cap == 0: nothing is written, 0 is returned.
;
;   Register plan (all callee-saved, because mw_morse_pattern_i is called):
;       RBX = read cursor in text          R12 = write cursor in out
;       R13 = start of out                 R14 = end of out (exclusive)
;       R15 = flags                        RBP = number of skipped characters
;   [RSP]   = the skipped pointer (kept on the stack: one register short)
;
;   C equivalent:
;       while (*text) {
;           c = *text++;
;           if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
;               if (flags & HAVE_LETTER) flags |= WORD_GAP;
;               continue;
;           }
;           p = pattern_of(c);
;           if (!p) { skipped++; continue; }
;           sep = !(flags & HAVE_LETTER) ? 0 : (flags & WORD_GAP) ? 3 : 1;
;           if (out + strlen(p) + sep + 1 > end) break;
;           if (sep == 3) copy " / "; else if (sep == 1) copy " ";
;           copy p;  flags = HAVE_LETTER;
;       }
;       *out = 0;
; -----------------------------------------------------------------------------
mw_morse_encode_asm:
    MW_ENTER
    push    rbx
    push    rbp
    push    r12
    push    r13
    push    r14
    push    r15
    push    rcx                         ; [rsp] = skipped pointer
    xor     eax, eax
    test    rdx, rdx
    jz      .leave                      ; cap == 0: nothing to do, return 0
    mov     rbx, rdi
    mov     r12, rsi
    mov     r13, rsi
    lea     r14, [rsi + rdx]
    xor     r15d, r15d
    xor     ebp, ebp

.scan:                                  ; while (*text)
    movzx   edi, byte [rbx]
    test    edi, edi
    jz      .end
    inc     rbx
    cmp     edi, ' '                    ; if (c is white space) ...
    je      .white
    cmp     edi, 9
    je      .white
    cmp     edi, 10
    je      .white
    cmp     edi, 13
    je      .white
    jmp     .character
.white:
    test    r15d, F_HAVE_LETTER         ; if (have_letter)
    jz      .scan                       ;     word_gap = 1;   continue;
    or      r15d, F_WORD_GAP
    jmp     .scan

.character:
    call    mw_morse_pattern_i          ; rax = pattern string or 0 (edi is the character)
    test    rax, rax
    jnz     .known
    inc     rbp                         ; unknown character: skipped++
    jmp     .scan

.known:
    xor     ecx, ecx                    ; rcx = strlen(pattern)
.measure:
    cmp     byte [rax + rcx], 0
    je      .measured
    inc     rcx
    jmp     .measure
.measured:
    xor     edx, edx                    ; rdx = size of the separator
    test    r15d, F_HAVE_LETTER
    jz      .sized
    mov     edx, 1
    test    r15d, F_WORD_GAP
    jz      .sized
    mov     edx, 3
.sized:
    lea     rsi, [r12 + rcx]            ; room needed: cursor + pattern + separator + NUL
    add     rsi, rdx
    inc     rsi
    cmp     rsi, r14
    ja      .end                        ; does not fit: stop (break)

    cmp     edx, 3
    je      .word_sep
    cmp     edx, 1
    je      .letter_sep
    jmp     .copy                       ; first letter: no separator
.word_sep:
    mov     byte [r12], ' '
    mov     byte [r12 + 1], '/'
    mov     byte [r12 + 2], ' '
    add     r12, 3
    jmp     .copy
.letter_sep:
    mov     byte [r12], ' '
    inc     r12
.copy:
    mov     rsi, rax                    ; copy the pattern string: REP MOVSB copies
    mov     rdi, r12                    ; RCX bytes from [RSI] to [RDI] (direction
    add     r12, rcx                    ; flag is clear by ABI)
    rep movsb
    mov     r15d, F_HAVE_LETTER         ; have_letter = 1, word_gap = 0
    jmp     .scan

.end:
    mov     byte [r12], 0
    mov     rdx, [rsp]                  ; skipped pointer
    test    rdx, rdx
    jz      .length
    mov     [rdx], rbp
.length:
    mov     rax, r12
    sub     rax, r13                    ; length = write cursor - start
.leave:
    add     rsp, 8                      ; drop the saved skipped pointer
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rbp
    pop     rbx
    MW_LEAVE

MW_NOEXEC_STACK
