; =============================================================================
; signal.asm  --  transmitter-side audio synthesis
; =============================================================================
;
;   mw_synth_tone   one stretch of a sine tone, from a sine lookup table and a
;                   32-bit phase accumulator (a tiny DDS oscillator)
;   mw_apply_fade   linear fade-in / fade-out of a PCM buffer (no key clicks)
;   mw_ramp_gain    per-sample gain that glides toward a target (live keying)
;
; See docs/ASSEMBLY.md.  ABI glue: mw_abi.inc.
; =============================================================================

%include "mw_abi.inc"

section .text

MW_GLOBAL mw_synth_tone
MW_GLOBAL mw_apply_fade
MW_GLOBAL mw_ramp_gain

; -----------------------------------------------------------------------------
; size_t mw_synth_tone(int16_t *out, size_t n, mw_osc_t *o)
;
;   RDI = out   destination, n int16 samples
;   RSI = n     number of samples to produce
;   RDX = o     oscillator state (layout in asm_interface.h):
;                 +0  u32 phase          (in/out: carried to the next call)
;                 +4  u32 phase_inc      round(f * 2^32 / sample_rate)
;                 +8  s32 amplitude_q15  0..32767
;                 +16 const s16 *lut     4096-entry sine table, Q15
;   returns RAX = n
;
; Direct digital synthesis, per sample:
;       index  = phase >> 20               (top 12 bits -> table index)
;       sample = (lut[index] * amplitude) >> 15
;       phase += phase_inc                 (wraps mod 2^32 = one cycle)
; Because the phase persists in the state, consecutive calls continue the same
; waveform without a jump.
; -----------------------------------------------------------------------------
mw_synth_tone:
    MW_ENTER
    mov     r8d,  [rdx + OSC_PHASE]
    mov     r9d,  [rdx + OSC_PHASE_INC]
    mov     r10d, [rdx + OSC_AMPLITUDE]
    mov     r11,  [rdx + OSC_LUT]
    mov     rax,  rsi                   ; return value = n
    test    rsi, rsi
    jz      .done
.sample:
    mov     ecx, r8d
    shr     ecx, OSC_LUT_SHIFT          ; table index 0..4095
    movsx   ecx, word [r11 + rcx*2]     ; sine, Q15
    imul    ecx, r10d                   ; * amplitude  -> Q30
    sar     ecx, 15                     ; back to Q15 = int16 range
    mov     [rdi], cx
    add     rdi, 2
    add     r8d, r9d                    ; advance the oscillator
    dec     rsi
    jnz     .sample
.done:
    mov     [rdx + OSC_PHASE], r8d      ; persist the phase
    MW_LEAVE

; -----------------------------------------------------------------------------
; void mw_apply_fade(int16_t *buf, size_t n, size_t ramp)
;
;   RDI = buf   RSI = n samples   RDX = ramp length in samples
;
;   Multiplies the first `ramp` samples by a rising gain 0..1 and the last
;   `ramp` samples by a falling gain, so each beep starts and ends smoothly
;   instead of with a click.  If 2*ramp > n the ramp is shortened to n/2.
;
;   gain(i) = (i * inv) >> 16   where inv = 2^31 / ramp   (gain in Q15)
; -----------------------------------------------------------------------------
mw_apply_fade:
    MW_ENTER
    mov     rcx, rsi
    shr     rcx, 1                      ; rcx = n/2 (max ramp)
    cmp     rdx, rcx
    cmova   rdx, rcx                    ; ramp = min(ramp, n/2)
    mov     rcx, rdx                    ; rcx = ramp
    test    rcx, rcx
    jz      .done
    mov     eax, 0x80000000             ; rax = 2^31 (zero-extended)
    xor     edx, edx
    div     rcx                         ; rax = 2^31 / ramp  (Q16 step)
    xor     r8d, r8d                    ; i = 0
.loop:
    mov     r9, r8
    imul    r9, rax
    shr     r9, 16                      ; r9 = gain (Q15), < 32768
    movsx   r10d, word [rdi + r8*2]     ; head sample
    imul    r10d, r9d
    sar     r10d, 15
    mov     [rdi + r8*2], r10w
    mov     r11, rsi
    sub     r11, r8
    dec     r11                         ; r11 = n - 1 - i
    movsx   r10d, word [rdi + r11*2]    ; tail sample
    imul    r10d, r9d
    sar     r10d, 15
    mov     [rdi + r11*2], r10w
    inc     r8
    cmp     r8, rcx
    jb      .loop
.done:
    MW_LEAVE

; -----------------------------------------------------------------------------
; size_t mw_ramp_gain(int16_t *buf, size_t n, mw_ramp_t *r)
;
;   RDI = buf   RSI = n samples   RDX = r:
;                 +0 s32 gain_q16    current gain (0 .. 65536 = 1.0), in/out
;                 +4 s32 target_q16  gain to glide toward
;                 +8 s32 step_q16    maximum change per sample (> 0)
;   returns RAX = n
;
;   For each sample the gain moves one step toward the target (never past it),
;   then   buf[i] = (buf[i] * gain) >> 16.   The live spacebar key uses this to
;   fade the tone in and out over a few milliseconds when the key goes down/up.
; -----------------------------------------------------------------------------
mw_ramp_gain:
    MW_ENTER
    mov     r8d,  [rdx + RAMP_GAIN]
    mov     r9d,  [rdx + RAMP_TARGET]
    mov     r10d, [rdx + RAMP_STEP]
    mov     rax,  rsi
    test    rsi, rsi
    jz      .done
.loop:
    cmp     r8d, r9d
    je      .apply
    jl      .up
    sub     r8d, r10d                   ; gliding down
    cmp     r8d, r9d
    jge     .apply
    mov     r8d, r9d                    ; do not undershoot
    jmp     .apply
.up:
    add     r8d, r10d                   ; gliding up
    cmp     r8d, r9d
    jle     .apply
    mov     r8d, r9d                    ; do not overshoot
.apply:
    movsx   r11, word [rdi]
    movsxd  rcx, r8d
    imul    r11, rcx                    ; 64-bit: |x| * 2^16 can exceed 32 bits
    sar     r11, 16
    mov     [rdi], r11w
    add     rdi, 2
    dec     rsi
    jnz     .loop
.done:
    mov     [rdx + RAMP_GAIN], r8d
    MW_LEAVE

MW_NOEXEC_STACK
