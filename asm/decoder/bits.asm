; =============================================================================
; bits.asm  --  a 64-frame history kept in one 64-bit register
; =============================================================================
;
; The decoder remembers, for each of the last 64 five-millisecond frames, one bit:
; "was a beep heard?".  Shifting, masking and bit scanning answer questions about
; that history in a few instructions.
;
; Syllabus topics used here
;   * Shift operations   : SHL by 1 to push a new bit, SHR in the bit counter
;   * Boolean operations : AND, OR, XOR, NEG, NOT on whole registers
;   * Bit manipulation   : BSF (find the lowest set bit), parallel bit counting
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_bits_push
MW_GLOBAL mw_bits_run_length
MW_GLOBAL mw_bits_popcount

; uint64_t mw_bits_push(uint64_t history, uint32_t bit)
;   history = (history << 1) | (bit & 1)       the newest frame is bit 0
mw_bits_push:
    MW_ENTER
    mov     rax, rdi
    shl     rax, 1
    and     esi, 1
    or      rax, rsi
    MW_LEAVE

; -----------------------------------------------------------------------------
; uint32_t mw_bits_run_length(uint64_t history)
;   How many of the newest frames are identical (1..64): the length of the
;   current run of equal bits starting at bit 0.
;
;   Trick:  mask = -(history & 1)      all ones if the newest bit is 1, else 0
;           x    = history ^ mask      bits equal to the newest bit become 0
;           run  = index of the lowest 1 bit of x   (BSF), or 64 if x == 0
; -----------------------------------------------------------------------------
mw_bits_run_length:
    MW_ENTER
    mov     rax, rdi
    mov     rcx, rax
    and     ecx, 1
    neg     rcx                         ; 0 or 0xFFFF...FFFF
    xor     rax, rcx
    jz      .all_equal                  ; ZF from the XOR
    bsf     rax, rax
    MW_LEAVE
.all_equal:
    mov     eax, 64
    MW_LEAVE

; -----------------------------------------------------------------------------
; uint32_t mw_bits_popcount(uint64_t v)       number of 1 bits, 0..64
;   Counts in parallel without a loop: add neighbouring bits, then pairs, then
;   nibbles, then sum the bytes with one multiplication.
;       v = v - ((v >> 1) & 0x5555...)                  2-bit sums
;       v = (v & 0x3333...) + ((v >> 2) & 0x3333...)    4-bit sums
;       v = (v + (v >> 4)) & 0x0F0F...                  byte sums
;       return (v * 0x0101...) >> 56                    add all bytes
; -----------------------------------------------------------------------------
mw_bits_popcount:
    MW_ENTER
    mov     rax, rdi
    mov     rcx, rax
    shr     rcx, 1
    mov     rdx, 0x5555555555555555
    and     rcx, rdx
    sub     rax, rcx
    mov     rcx, 0x3333333333333333
    mov     rdx, rax
    and     rax, rcx
    shr     rdx, 2
    and     rdx, rcx
    add     rax, rdx
    mov     rdx, rax
    shr     rdx, 4
    add     rax, rdx
    mov     rcx, 0x0F0F0F0F0F0F0F0F
    and     rax, rcx
    mov     rcx, 0x0101010101010101
    imul    rax, rcx
    shr     rax, 56
    MW_LEAVE

MW_NOEXEC_STACK
