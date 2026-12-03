; =============================================================================
; detect.asm  --  receiver-side beep detection (Goertzel filter, signal statistics)
; =============================================================================
;
;   mw_goertzel_power   energy of ONE frequency in a block of samples
;   mw_signal_stats     sum of squares and peak of a block of samples
;
; See docs/ASSEMBLY.md for the maths.  ABI glue: mw_abi.inc.
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_goertzel_power
MW_GLOBAL mw_signal_stats

; -----------------------------------------------------------------------------
; size_t mw_goertzel_power(const int16_t *x, uint32_t n,
;                          const double *coeff, double *power)
;
;   RDI = x       n PCM samples (int16)
;   RSI = n       number of samples
;   RDX = coeff   pointer to ONE double: 2*cos(2*pi*f / sample_rate)
;   RCX = power   pointer to ONE double (out): squared magnitude of the DFT of
;                 the block at frequency f.  A pure tone of amplitude A over
;                 n samples gives (A*n/2)^2.
;   returns RAX = n
;
; Goertzel recurrence, per sample (one filter, double precision):
;       s0 = x[i] + coeff * s1 - s2        s2 = s1 ; s1 = s0
; and after the last sample:
;       power = s1*s1 + s2*s2 - coeff*s1*s2
; This is a single-frequency DFT bin computed with one multiply per sample, far
; cheaper than a full FFT when only the beep pitch matters.
; Only xmm0-xmm4 are used (xmm6-15 are callee-saved on Windows).
; -----------------------------------------------------------------------------
mw_goertzel_power:
    MW_ENTER
    mov     esi, esi                    ; zero-extend n
    mov     r8, rsi                     ; remember n for the return value
    movsd   xmm0, [rdx]                 ; coeff
    xorpd   xmm1, xmm1                  ; s1 = 0
    xorpd   xmm2, xmm2                  ; s2 = 0
    test    rsi, rsi
    jz      .finish
.sample:
    movsx   eax, word [rdi]
    xorpd   xmm3, xmm3                  ; break the false dependency of cvtsi2sd
    cvtsi2sd xmm3, eax
    movapd  xmm4, xmm0
    mulsd   xmm4, xmm1                  ; coeff * s1
    addsd   xmm4, xmm3                  ; + x
    subsd   xmm4, xmm2                  ; - s2          -> s0
    movapd  xmm2, xmm1                  ; s2 = s1
    movapd  xmm1, xmm4                  ; s1 = s0
    add     rdi, 2
    dec     rsi
    jnz     .sample
.finish:
    movapd  xmm3, xmm1
    mulsd   xmm3, xmm3                  ; s1^2
    movapd  xmm4, xmm2
    mulsd   xmm4, xmm4                  ; s2^2
    addsd   xmm3, xmm4
    movapd  xmm4, xmm0
    mulsd   xmm4, xmm1
    mulsd   xmm4, xmm2                  ; coeff*s1*s2
    subsd   xmm3, xmm4
    movsd   [rcx], xmm3
    mov     rax, r8
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_signal_stats(const int16_t *x, size_t n, uint64_t *out)
;
;   RDI = x   RSI = n   RDX = out (2 x uint64)
;   out[0] = sum of x[i]^2        (RMS = sqrt(out[0]/n))
;   out[1] = max |x[i]|           (peak, 0..32768)
;   returns RAX = n
; -----------------------------------------------------------------------------
mw_signal_stats:
    MW_ENTER
    xor     eax, eax                    ; rax = sum of squares (64-bit)
    xor     r8d, r8d                    ; r8  = peak
    mov     rcx, rsi                    ; rcx = samples left (arg4 is unused)
    test    rcx, rcx
    jz      .store
.loop:
    movsx   r9d, word [rdi]
    mov     r10d, r9d
    imul    r9d, r9d                    ; x^2 <= 2^30, fits in 32 bits
    add     rax, r9                     ; (upper half of r9 is zero after 32-bit imul)
    mov     r11d, r10d                  ; |x| = (x ^ (x>>31)) - (x>>31)
    sar     r11d, 31
    xor     r10d, r11d
    sub     r10d, r11d
    cmp     r10d, r8d
    cmova   r8d, r10d
    add     rdi, 2
    dec     rcx
    jnz     .loop
.store:
    mov     [rdx], rax
    mov     [rdx + 8], r8
    mov     rax, rsi
    MW_LEAVE

MW_NOEXEC_STACK
