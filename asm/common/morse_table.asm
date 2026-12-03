; =============================================================================
; morse_table.asm  --  the Morse code table and everything that works on patterns
; =============================================================================
;
; Syllabus topics used here
;   * Number systems / bit operations : patterns are packed into integers with
;     shifts and OR (mw_pack_pattern), unpacked with BSR and BT, and numbers are
;     printed in binary and hexadecimal (mw_format_binary, mw_format_hex)
;   * Arrays and strings              : the table is an array of fixed-size records
;     holding NUL-terminated strings; two lookup arrays are built from it
;   * Indirect addressing             : [base + index*scale] everywhere
;   * Stack, CALL/RET, recursion      : mw_pack_rec_i calls itself and keeps one
;     register on the stack across the call
;   * Reentrancy                      : the lookups only READ the tables and keep
;     their working data in registers/stack, so several threads can call them
;     at once (mw_morse_init writes the tables once, before any lookup)
;   * Multi-module program            : text.asm and letters.asm call routines of
;     this file (names ending in _i), C calls the exported ones
; =============================================================================

%include "mw_abi.inc"

%define REC_SIZE 10                 ; record = 1 byte character + 9 bytes pattern (NUL padded)

; ENTRY 'A', ".-"  ->  db 'A', ".-", 0, 0, ... (10 bytes in total)
%macro ENTRY 2
    db %1
    db %2
    %strlen entry_len %2
    times (9 - entry_len) db 0
%endmacro

MW_RODATA

morse_table:
    ENTRY 'A', ".-"
    ENTRY 'B', "-..."
    ENTRY 'C', "-.-."
    ENTRY 'D', "-.."
    ENTRY 'E', "."
    ENTRY 'F', "..-."
    ENTRY 'G', "--."
    ENTRY 'H', "...."
    ENTRY 'I', ".."
    ENTRY 'J', ".---"
    ENTRY 'K', "-.-"
    ENTRY 'L', ".-.."
    ENTRY 'M', "--"
    ENTRY 'N', "-."
    ENTRY 'O', "---"
    ENTRY 'P', ".--."
    ENTRY 'Q', "--.-"
    ENTRY 'R', ".-."
    ENTRY 'S', "..."
    ENTRY 'T', "-"
    ENTRY 'U', "..-"
    ENTRY 'V', "...-"
    ENTRY 'W', ".--"
    ENTRY 'X', "-..-"
    ENTRY 'Y', "-.--"
    ENTRY 'Z', "--.."
    ENTRY '0', "-----"
    ENTRY '1', ".----"
    ENTRY '2', "..---"
    ENTRY '3', "...--"
    ENTRY '4', "....-"
    ENTRY '5', "....."
    ENTRY '6', "-...."
    ENTRY '7', "--..."
    ENTRY '8', "---.."
    ENTRY '9', "----."
    ENTRY '.', ".-.-.-"
    ENTRY ',', "--..--"
    ENTRY '?', "..--.."
    ENTRY "'", ".----."
    ENTRY '!', "-.-.--"
    ENTRY '/', "-..-."
    ENTRY '(', "-.--."
    ENTRY ')', "-.--.-"
    ENTRY '&', ".-..."
    ENTRY ':', "---..."
    ENTRY ';', "-.-.-."
    ENTRY '=', "-...-"
    ENTRY '+', ".-.-."
    ENTRY '-', "-....-"
    ENTRY '_', "..--.-"
    ENTRY '"', ".-..-."
    ENTRY '$', "...-..-"
    ENTRY '@', ".--.-."
morse_table_end:

%define MORSE_COUNT ((morse_table_end - morse_table) / REC_SIZE)

hexdigits: db "0123456789ABCDEF"

section .bss
align 8
by_char:  resq 256                  ; by_char[c] = address of c's pattern string, or 0
by_code:  resb 512                  ; by_code[packed pattern] = character, or 0
ready:    resb 1                    ; 1 once the two arrays above are built

section .text

MW_GLOBAL mw_morse_init
MW_GLOBAL mw_morse_count
MW_GLOBAL mw_morse_record
MW_GLOBAL mw_morse_pattern
MW_GLOBAL mw_morse_char
MW_GLOBAL mw_pack_pattern
MW_GLOBAL mw_pack_pattern_rec
MW_GLOBAL mw_unpack_pattern
MW_GLOBAL mw_format_binary
MW_GLOBAL mw_format_hex
global mw_morse_init_i
global mw_morse_pattern_i
global mw_pack_pattern_i
global mw_pack_rec_i

; -----------------------------------------------------------------------------
; mw_pack_pattern_i   (internal)   rdi = text of '.' and '-', rsi = length (1..8)
;   returns eax = code 2..511, or 0 if the length is wrong or a character is invalid.
;
;   code = 1;  for each symbol:  code = (code << 1) | (symbol == '-')
;   C equivalent:
;       unsigned code = 1;
;       for (i = 0; i < len; i++) {
;           if (s[i] == '.')       code <<= 1;
;           else if (s[i] == '-')  code = (code << 1) | 1;
;           else return 0;
;       }
; -----------------------------------------------------------------------------
mw_pack_pattern_i:
    mov     eax, 1
    test    rsi, rsi
    jz      .bad                        ; if (len == 0) fail
    cmp     rsi, 8
    ja      .bad                        ; if (len > 8) fail
.next:                                  ; do { ... } while (--len)
    movzx   ecx, byte [rdi]
    cmp     cl, '.'
    je      .dot
    cmp     cl, '-'
    jne     .bad
    lea     eax, [rax*2 + 1]            ; dash: shift left, append a 1 bit
    jmp     .step
.dot:
    add     eax, eax                    ; dot: shift left (append a 0 bit)
.step:
    inc     rdi
    dec     rsi
    jnz     .next
    ret
.bad:
    xor     eax, eax
    ret

; -----------------------------------------------------------------------------
; mw_pack_rec_i   (internal, RECURSIVE)   rdi = text, rsi = length (0..8)
;   returns eax = packed code of the first `length` symbols, 0 if a symbol is bad.
;
;   The code of a pattern is the code of the pattern WITHOUT its last symbol,
;   shifted left, with the last symbol appended:
;       pack(s, 0) = 1
;       pack(s, n) = pack(s, n-1) * 2 + (s[n-1] == '-')
;   C equivalent:
;       unsigned pack(const char *s, size_t n) {
;           if (n == 0) return 1;
;           unsigned c = pack(s, n - 1);
;           if (c == 0) return 0;
;           if (s[n-1] == '.') return c * 2;
;           if (s[n-1] == '-') return c * 2 + 1;
;           return 0;
;       }
;   Each call level uses 16 bytes of stack (return address + the saved RBX), so
;   the deepest call here (8 symbols) uses 144 bytes.  Nothing but the stack is
;   written, so the routine is reentrant.
; -----------------------------------------------------------------------------
mw_pack_rec_i:
    test    rsi, rsi
    jnz     .recurse
    mov     eax, 1                      ; base case: just the marker bit
    ret
.recurse:
    push    rbx                         ; callee-saved: will hold the last symbol
    movzx   ebx, byte [rdi + rsi - 1]   ; last symbol of this level
    dec     rsi                         ; the problem gets one symbol shorter
    call    mw_pack_rec_i               ; <-- the routine calls itself
    test    eax, eax
    jz      .out                        ; an invalid prefix stays invalid
    cmp     bl, '.'
    je      .dot
    cmp     bl, '-'
    jne     .invalid
    lea     eax, [rax*2 + 1]
    jmp     .out
.dot:
    add     eax, eax
    jmp     .out
.invalid:
    xor     eax, eax
.out:
    pop     rbx
    ret

; -----------------------------------------------------------------------------
; mw_morse_init_i   (internal)   builds by_char[] and by_code[] from the table.
;   Safe to call any number of times (does nothing after the first).
;   Registers: uses RBX R12-R14 (saved), clobbers RAX RCX RDX RSI RDI.
; -----------------------------------------------------------------------------
mw_morse_init_i:
    cmp     byte [rel ready], 0
    jne     .done
    push    rbx
    push    r12
    push    r13
    push    r14
    lea     rbx, [rel morse_table]      ; rbx = current record
    mov     r12d, MORSE_COUNT           ; r12 = records left
    lea     r13, [rel by_char]
    lea     r14, [rel by_code]
.record:
    movzx   eax, byte [rbx]             ; the character
    lea     rdi, [rbx + 1]              ; its pattern string
    mov     [r13 + rax*8], rdi          ; by_char[c] = pattern
    lea     ecx, [rax - 'A']            ; letters also get their lower-case slot:
    cmp     ecx, 25                     ;   if ('A' <= c && c <= 'Z')
    ja      .not_letter
    or      eax, 0x20                   ;       by_char[c | 0x20] = pattern   (bit 5 = lower case)
    mov     [r13 + rax*8], rdi
.not_letter:
    xor     esi, esi                    ; rsi = strlen(pattern)
.length:
    cmp     byte [rdi + rsi], 0
    je      .have_length
    inc     rsi
    jmp     .length
.have_length:
    call    mw_pack_pattern_i           ; eax = code of this pattern
    movzx   ecx, byte [rbx]
    mov     [r14 + rax], cl             ; by_code[code] = character
    add     rbx, REC_SIZE
    dec     r12d
    jnz     .record
    mov     byte [rel ready], 1
    pop     r14
    pop     r13
    pop     r12
    pop     rbx
.done:
    ret

; -----------------------------------------------------------------------------
; mw_morse_pattern_i   (internal)   rdi = character code (unsigned)
;   returns rax = address of its pattern string (".-" ...), or 0 if it has none.
; -----------------------------------------------------------------------------
mw_morse_pattern_i:
    cmp     edi, 255
    ja      .none                       ; also catches negative values
    mov     edi, edi
    push    rdi                         ; init clobbers RDI: keep the character
    call    mw_morse_init_i
    pop     rdi
    lea     rax, [rel by_char]
    mov     rax, [rax + rdi*8]
    ret
.none:
    xor     eax, eax
    ret

; ============================ exported (C ABI) ================================

; int mw_morse_init(void)  -> number of table entries
mw_morse_init:
    MW_ENTER
    call    mw_morse_init_i
    mov     eax, MORSE_COUNT
    MW_LEAVE

; int mw_morse_count(void)
mw_morse_count:
    mov     eax, MORSE_COUNT
    ret

; const char *mw_morse_record(size_t index)
;   address of record `index` (byte 0 = character, bytes 1.. = pattern), NULL if out of range
mw_morse_record:
    MW_ENTER
    xor     eax, eax
    cmp     rdi, MORSE_COUNT
    jae     .out
    imul    rax, rdi, REC_SIZE
    lea     rcx, [rel morse_table]
    add     rax, rcx
.out:
    MW_LEAVE

; const char *mw_morse_pattern(int ch)
mw_morse_pattern:
    MW_ENTER
    call    mw_morse_pattern_i
    MW_LEAVE

; int mw_morse_char(const char *pattern, size_t len)
;   the character whose pattern is given (".-" -> 'A'), 0 if there is none.
;   Uses the RECURSIVE packer, then one array lookup.
mw_morse_char:
    MW_ENTER
    test    rsi, rsi
    jz      .none
    cmp     rsi, 8
    ja      .none
    call    mw_pack_rec_i               ; eax = code (0 if invalid)
    test    eax, eax
    jz      .none
    push    rax
    call    mw_morse_init_i
    pop     rax
    lea     rcx, [rel by_code]
    movzx   eax, byte [rcx + rax]       ; by_code[code]
    MW_LEAVE
.none:
    xor     eax, eax
    MW_LEAVE

; uint32_t mw_pack_pattern(const char *s, size_t len)       (iterative)
mw_pack_pattern:
    MW_ENTER
    call    mw_pack_pattern_i
    MW_LEAVE

; uint32_t mw_pack_pattern_rec(const char *s, size_t len)   (recursive)
mw_pack_pattern_rec:
    MW_ENTER
    test    rsi, rsi
    jz      .bad
    cmp     rsi, 8
    ja      .bad
    call    mw_pack_rec_i
    MW_LEAVE
.bad:
    xor     eax, eax
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_unpack_pattern(uint32_t code, char *out)
;   The inverse of packing: writes the dots and dashes of `code` (2..511) as a
;   NUL-terminated string and returns the number of symbols (0 if code is invalid).
;
;   The position of the highest 1 bit (BSR) is the number of symbols; the bits
;   below it are the symbols, most significant first (BT copies one bit into CF).
;   C equivalent:
;       int n = 31 - clz(code);                    // highest set bit
;       for (int i = n - 1; i >= 0; i--) *out++ = (code >> i) & 1 ? '-' : '.';
; -----------------------------------------------------------------------------
mw_unpack_pattern:
    MW_ENTER
    mov     eax, edi
    cmp     eax, 2
    jb      .bad
    cmp     eax, 511
    ja      .bad
    bsr     ecx, eax                    ; ecx = index of the marker bit = number of symbols
    mov     r9d, ecx                    ; remember the length
    mov     r8, rsi                     ; output cursor
.symbol:
    test    ecx, ecx
    jz      .end
    dec     ecx
    mov     dl, '.'
    bt      eax, ecx                    ; CF = bit number ecx of the code
    jnc     .store
    mov     dl, '-'
.store:
    mov     [r8], dl
    inc     r8
    jmp     .symbol
.end:
    mov     byte [r8], 0
    mov     eax, r9d
    MW_LEAVE
.bad:
    mov     byte [rsi], 0
    xor     eax, eax
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_format_binary(uint32_t value, size_t nbits, char *out)
;   Writes the lowest `nbits` (1..32) bits of value as '0'/'1', most significant
;   first, NUL-terminated.  Returns nbits (0 and "" if nbits is out of range).
;   `bt` copies the bit into the carry flag and `adc al, 0` adds it to '0', which
;   turns the bit into its digit without any branch.
; -----------------------------------------------------------------------------
mw_format_binary:
    MW_ENTER
    mov     r8, rdx                     ; output cursor
    mov     ecx, esi
    test    ecx, ecx
    jz      .bad
    cmp     ecx, 32
    ja      .bad
    mov     r9d, ecx
.digit:
    dec     ecx
    mov     al, '0'
    bt      edi, ecx
    adc     al, 0                       ; '0' + carry
    mov     [r8], al
    inc     r8
    test    ecx, ecx
    jnz     .digit
    mov     byte [r8], 0
    mov     eax, r9d
    MW_LEAVE
.bad:
    mov     byte [r8], 0
    xor     eax, eax
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_format_hex(uint32_t value, size_t ndigits, char *out)
;   Writes the lowest `ndigits` (1..8) hexadecimal digits, upper case, NUL-terminated.
;   Each digit is (value >> 4*i) & 15 used as an index into "0123456789ABCDEF".
; -----------------------------------------------------------------------------
mw_format_hex:
    MW_ENTER
    mov     r8, rdx
    mov     r9d, esi
    test    esi, esi
    jz      .bad
    cmp     esi, 8
    ja      .bad
    lea     r10, [rel hexdigits]
    lea     ecx, [rsi*4]                ; bit position just above the top digit
.digit:
    sub     ecx, 4
    mov     eax, edi
    shr     eax, cl                     ; bring the digit to the bottom ...
    and     eax, 15                     ; ... and mask it
    mov     al, [r10 + rax]             ; indirect addressing into the digit string
    mov     [r8], al
    inc     r8
    test    ecx, ecx
    jnz     .digit
    mov     byte [r8], 0
    mov     eax, r9d
    MW_LEAVE
.bad:
    mov     byte [r8], 0
    xor     eax, eax
    MW_LEAVE

MW_NOEXEC_STACK
