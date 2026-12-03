/* decoder.h -- streaming Morse decoder: audio samples in, text out.
 *
 * The same decoder serves a recorded WAV file and the live microphone: audio is
 * pushed in with mw_decoder_feed() in blocks of any size and the decoded text
 * grows as the beeps are understood.
 */
#ifndef MW_DECODER_H
#define MW_DECODER_H

#include "morsewave.h"

#define MW_DEC_MAX_TEXT 65536
#define MW_DEC_LOG      12          /* recent letters kept for the live display */

typedef struct {
    uint32_t rate;          /* sample rate of the audio that will be fed       */
    double   tone_hz;       /* pitch of the beeps to listen for                */
    int      sensitivity;   /* 1 (strict) .. 9 (very sensitive); 5 = normal    */
    double   initial_wpm;   /* first guess of the sender's speed               */
} mw_dec_cfg_t;

typedef struct { char pattern[12]; char ch; } mw_dec_letter_t;

#define MW_DEC_HIST 24

typedef struct mw_decoder {
    /* ---- results the user interface reads ---------------------------------- */
    char     text[MW_DEC_MAX_TEXT];     /* everything decoded so far            */
    size_t   text_len;
    int      tone_on;                   /* a beep is being heard right now      */
    double   rms_dbfs;                  /* loudness of the input (decaying peak)*/
    double   tone_dbfs;                 /* strength of the beep tone, last frame*/
    double   noise_dbfs;                /* background level between beeps       */
    double   unit_ms, wpm;              /* current estimate of the sender's speed */
    unsigned beeps, letters, unknown_letters, words;
    char     partial[16];               /* dots/dashes of the letter in progress */
    double   seconds_since_tone;        /* time since the last beep was heard   */
    double   seconds_fed;               /* audio processed so far               */
    mw_dec_letter_t log[MW_DEC_LOG];    /* the last letters, oldest first       */
    int      log_count;

    /* ---- internal state ------------------------------------------------------- */
    uint32_t rate;
    double   tone_hz, coeff, frame_s, dom_on, dom_off, amp_min;
    size_t   frame_len, fill;
    int16_t *frame;
    double   peak, disp_rms, noise;
    int      on, activity;              /* activity = beep frames among the last 64 */
    uint64_t bits;                      /* history: bit 0 = newest frame, 1 = beep  */
    uint64_t fi, on_start, off_start, gap_len, last_tone_fi;
    int      seen_beep;
    double   unit;                                  /* frames per Morse unit     */
    unsigned char hist_on[MW_DEC_HIST];
    double   hist_len[MW_DEC_HIST];
    int      hist_head, hist_n;
    uint32_t cur[16];                               /* beep lengths of the open letter */
    int      cur_n;
    int      letter_open, space_pending;
    double   noise_amp;                             /* background level at the beep pitch */
    double   ln_unit_sum;                           /* for the 2-pass file decode */
    unsigned ln_unit_n;
} mw_decoder_t;

void mw_dec_cfg_default(mw_dec_cfg_t *c);

mw_decoder_t *mw_decoder_new(const mw_dec_cfg_t *cfg);   /* NULL on bad cfg / memory */
void mw_decoder_free(mw_decoder_t *d);
void mw_decoder_reset(mw_decoder_t *d);                  /* forget text and timing   */
void mw_decoder_feed(mw_decoder_t *d, const int16_t *samples, size_t n);
void mw_decoder_finish(mw_decoder_t *d);                 /* end of input: flush last letter */

/* One-shot helper: decodes a whole buffer.  *text is malloc'd (free it).
 * Because the whole recording is available, it runs twice: the first pass
 * learns the sender's typical speed, the second pass starts from that speed so
 * even the first letters are read correctly (a live decoder has to guess). */
int mw_decode_samples(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg,
                      char **text, mw_decoder_t **final_state /* optional */);

/* Finds the pitch (Hz) of the strongest steady tone in a recording, 300..2500 Hz,
 * by scanning with the Goertzel routine; returns 0 if the audio holds no signal. */
double mw_detect_tone_hz(const int16_t *x, size_t n, uint32_t rate);

#endif
