/* asm_interface.h -- C view of the NASM routines in asm/.
 *
 * ABI: every routine uses the platform's native C calling convention (System V
 * AMD64 on Linux, Microsoft x64 on Windows), so the C compiler needs no special
 * attributes.  Each takes at most four integer/pointer arguments (no floats by
 * value) and returns an integer in RAX.  asm/common/mw_abi.inc normalises the argument
 * registers.  Routines may clobber RAX RCX RDX RSI RDI R8-R11 XMM0-XMM5 and
 * preserve RBX RBP R12-R15 XMM6-XMM15.  Pointers need no alignment.
 */
#ifndef MW_ASM_INTERFACE_H
#define MW_ASM_INTERFACE_H

#include <stddef.h>
#include <stdint.h>
#include <assert.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- oscillator state used by mw_synth_tone (layout is ABI!) -------------- */
#define MW_SINE_LUT_SIZE 4096                /* 12-bit index, Q15 samples    */

typedef struct mw_osc {
    uint32_t phase;                /* +0   32-bit phase accumulator (in/out)   */
    uint32_t phase_inc;            /* +4   round(f * 2^32 / sample_rate)       */
    int32_t  amplitude_q15;        /* +8   0..32767                            */
    uint32_t reserved;             /* +12                                      */
    const int16_t *lut;            /* +16  MW_SINE_LUT_SIZE entries, Q15       */
} mw_osc_t;

static_assert(offsetof(mw_osc_t, phase) == 0,         "asm offset");
static_assert(offsetof(mw_osc_t, phase_inc) == 4,     "asm offset");
static_assert(offsetof(mw_osc_t, amplitude_q15) == 8, "asm offset");
static_assert(offsetof(mw_osc_t, lut) == 16,          "asm offset");

/* ---- gain ramp state used by mw_ramp_gain (layout is ABI!) ---------------- */
typedef struct mw_ramp {
    int32_t gain_q16;              /* +0   current gain, 65536 = 1.0 (in/out)  */
    int32_t target_q16;            /* +4   gain to glide toward                */
    int32_t step_q16;              /* +8   max change per sample, > 0          */
} mw_ramp_t;

static_assert(offsetof(mw_ramp_t, gain_q16) == 0,   "asm offset");
static_assert(offsetof(mw_ramp_t, target_q16) == 4, "asm offset");
static_assert(offsetof(mw_ramp_t, step_q16) == 8,   "asm offset");

/* ---- run record produced by mw_notation_to_runs (layout is ABI!) ---------- */
typedef struct mw_run {
    uint32_t tone;                 /* +0   1 = beep, 0 = silence               */
    uint32_t units;                /* +4   length in Morse units               */
} mw_run_t;
static_assert(sizeof(mw_run_t) == 8, "asm record size");

/* ======== asm/encoder/synth.asm ========================================== */
/* Writes n samples of the oscillator's tone to out[]; updates o->phase. Returns n. */
size_t   mw_synth_tone(int16_t *out, size_t n, mw_osc_t *o);
/* Linear fade-in over the first `ramp` samples and fade-out over the last. */
void     mw_apply_fade(int16_t *buf, size_t n, size_t ramp);
/* Multiplies buf[] by a gain that glides toward r->target_q16. Returns n. */
size_t   mw_ramp_gain(int16_t *buf, size_t n, mw_ramp_t *r);

/* ======== asm/encoder/text.asm =========================================== */
/* Text -> notation ("SOS HI" -> "... --- ... / .... .."). Unknown characters are
 * counted in *skipped (may be NULL). Output is NUL-terminated, at most cap-1 long.
 * Returns the notation length. */
size_t   mw_morse_encode_asm(const char *text, char *out, size_t cap, size_t *skipped);

/* ======== asm/encoder/timeline.asm ======================================= */
/* Notation -> beeps/silences in units. runs[] needs 2*strlen(notation) records.
 * *beeps (may be NULL) = number of beeps. Returns the number of records. */
size_t   mw_notation_to_runs(const char *notation, mw_run_t *runs, size_t *beeps);
/* Sum of the units of n records. */
size_t   mw_runs_total_units(const mw_run_t *runs, size_t n);

/* ======== asm/encoder/wavhdr.asm ========================================= */
/* Writes the 44-byte header of a mono 16-bit PCM WAV. Returns 44. */
size_t   mw_wav_header(uint8_t *out, uint32_t nsamples, uint32_t rate);
uint32_t mw_load_le16(const uint8_t *p);
uint32_t mw_load_le32(const uint8_t *p);
uint32_t mw_load_be32(const uint8_t *p);
void     mw_store_be32(uint8_t *p, uint32_t v);
uint32_t mw_bswap32(uint32_t v);
/* First byte of the dword 0x01020304 in memory: 4 on little endian. */
uint32_t mw_endian_probe(void);

/* ======== asm/common/morse_table.asm ===================================== */
/* The Morse table lives in assembly data.  Lookups initialise it on first use;
 * call mw_morse_init() once at start-up if threads will use it (see tests). */
int         mw_morse_init(void);                   /* returns the entry count   */
int         mw_morse_count(void);
/* Record `index`: byte 0 = character, bytes 1..9 = NUL-padded pattern. NULL if out of range. */
const char *mw_morse_record(size_t index);
const char *mw_morse_pattern(int ch);              /* ch -> ".-" or NULL        */
int         mw_morse_char(const char *pattern, size_t len);  /* ".-" -> 'A' or 0 (recursive packer) */
/* ".-.." -> code 2..511 (dot=0, dash=1, leading 1 marker); 0 if invalid. */
uint32_t    mw_pack_pattern(const char *s, size_t len);       /* iterative */
uint32_t    mw_pack_pattern_rec(const char *s, size_t len);   /* recursive */
/* code -> pattern text in out (needs 9 bytes), returns its length; 0 for invalid code. */
size_t      mw_unpack_pattern(uint32_t code, char *out);
/* value -> `nbits` binary digits / `ndigits` hex digits in out (+NUL). Return the count. */
size_t      mw_format_binary(uint32_t value, size_t nbits, char *out);
size_t      mw_format_hex(uint32_t value, size_t ndigits, char *out);

/* ======== asm/decoder/detect.asm ========================================= */
/* *power = |DFT(x, f)|^2 for coeff = 2*cos(2*pi*f/fs). Returns n. */
size_t   mw_goertzel_power(const int16_t *x, uint32_t n, const double *coeff, double *power);
/* out[0] = sum of squares, out[1] = peak |x|.  Returns n. */
size_t   mw_signal_stats(const int16_t *x, size_t n, uint64_t *out2);

/* ======== asm/decoder/letters.asm ======================================== */
/* frames[i] >= dash_at ? '-' : '.' for n beeps, NUL-terminated in out. Returns n. */
size_t   mw_beeps_to_pattern(const uint32_t *frames, size_t n, uint32_t dash_at, char *out);

/* ======== asm/decoder/bits.asm =========================================== */
uint64_t mw_bits_push(uint64_t history, uint32_t bit);   /* (h << 1) | bit            */
uint32_t mw_bits_run_length(uint64_t history);           /* newest equal bits, 1..64  */
uint32_t mw_bits_popcount(uint64_t v);                   /* number of 1 bits          */

#ifdef __cplusplus
}
#endif
#endif
