/* decoder.c -- Morse decoder.
 *
 * Pipeline
 * --------
 * 1. The audio is cut into 5 ms frames.  For every frame the assembly routines
 *    measure (a) how much energy there is at the beep pitch (Goertzel filter)
 *    and (b) the total energy.  A frame "has a beep" when the pitch carries a
 *    large share of the energy (dominance) and is loud enough compared with the
 *    recent loudest beep, so steady noise and speech are ignored.
 * 2. Frames are grouped into runs: beep (tone on) and silence (tone off).  Runs
 *    shorter than 15 ms are treated as noise and removed.
 * 3. The speed of the sender is not assumed.  After each run the decoder fits a
 *    "unit" length u such that beeps are about 1u (dot) or 3u (dash) long and
 *    gaps about 1u, 3u or 7u.  This is what lets it follow a person who keys by
 *    hand at an uneven speed.
 * 4. Beeps are collected into a letter; a gap longer than 2u ends the letter and
 *    a gap longer than 5u ends the word.  The dots and dashes are packed into a
 *    number by the assembly routine mw_pack_pattern_rec and looked up in the table.
 */
#include "decoder.h"
#include "morse.h"
#include "asm_interface.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_SECONDS   0.005
#define CONFIRM_FRAMES  2          /* a state change must last this long to count   */
#define MIN_BEEP_FRAMES 3          /* shorter beeps (15 ms) are discarded as noise  */
#define MIN_UNIT        3.0        /* frames: 15 ms  -> 80 wpm                      */
#define MAX_UNIT        240.0      /* frames: 1.2 s  -> 1 wpm                       */
#define PRIOR_WEIGHT    0.10
#define TRUNC_ERR       0.40       /* cap on the squared log error of one run       */
#define DOT_DASH_AT     2.0        /* units: boundary between dot and dash          */
#define LETTER_GAP_AT   2.0        /* units: silence that ends a letter             */
#define WORD_GAP_AT     5.0        /* units: silence that ends a word               */
#define SNR_GATE        3.0        /* a beep must stand out this much over the background */
#define DECAY_SECONDS   2.0        /* how fast the remembered loudest beep fades    */

static double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double sq(double x) { return x * x; }

void mw_dec_cfg_default(mw_dec_cfg_t *c)
{
    c->rate = MW_DEFAULT_RATE; c->tone_hz = MW_DEFAULT_TONE_HZ;
    c->sensitivity = 5; c->initial_wpm = MW_DEFAULT_WPM;
}

mw_decoder_t *mw_decoder_new(const mw_dec_cfg_t *cfg)
{
    if (!cfg || cfg->rate < 8000 || cfg->rate > 192000) return NULL;
    if (cfg->tone_hz < MW_MIN_TONE_HZ || cfg->tone_hz > MW_MAX_TONE_HZ || cfg->tone_hz > cfg->rate / 2.5) return NULL;
    if (cfg->sensitivity < 1 || cfg->sensitivity > 9) return NULL;
    mw_decoder_t *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->rate = cfg->rate;
    d->tone_hz = cfg->tone_hz;
    d->frame_len = (size_t)lrint(cfg->rate * FRAME_SECONDS);
    d->frame_s = (double)d->frame_len / cfg->rate;
    d->coeff = 2.0 * cos(2.0 * 3.14159265358979323846 * cfg->tone_hz / cfg->rate);
    d->frame = malloc(d->frame_len * sizeof *d->frame);
    if (!d->frame) { free(d); return NULL; }
    /* sensitivity -> detection thresholds */
    int s = cfg->sensitivity;
    d->dom_on  = 0.20 - 0.02 * s;               /* 0.18 .. 0.02                      */
    d->dom_off = d->dom_on * 0.5;
    d->amp_min = 30.0 * pow(1.5, 5 - s);        /* in int16 units                    */
    double wpm = cfg->initial_wpm > 0 ? cfg->initial_wpm : MW_DEFAULT_WPM;
    d->unit = clampd(1.2 / wpm / d->frame_s, MIN_UNIT, MAX_UNIT);
    mw_decoder_reset(d);
    d->unit = clampd(1.2 / wpm / d->frame_s, MIN_UNIT, MAX_UNIT);
    d->unit_ms = d->unit * d->frame_s * 1000.0;
    d->wpm = 1200.0 / d->unit_ms;
    return d;
}

void mw_decoder_free(mw_decoder_t *d)
{
    if (!d) return;
    free(d->frame);
    free(d);
}

void mw_decoder_reset(mw_decoder_t *d)
{
    d->text[0] = '\0'; d->text_len = 0;
    d->tone_on = 0; d->rms_dbfs = d->tone_dbfs = d->noise_dbfs = -120.0;
    d->beeps = d->letters = d->unknown_letters = d->words = 0;
    d->partial[0] = '\0'; d->seconds_since_tone = 0; d->seconds_fed = 0;
    d->log_count = 0; memset(d->log, 0, sizeof d->log);
    d->fill = 0; d->peak = 0; d->disp_rms = 0; d->noise = -1;
    d->on = 0; d->bits = 0; d->activity = 0; d->fi = 0;
    d->on_start = d->off_start = d->gap_len = d->last_tone_fi = 0;
    d->seen_beep = 0;
    d->hist_head = d->hist_n = 0;
    d->cur_n = 0; d->letter_open = 0; d->space_pending = 0; d->noise_amp = 0;
    d->ln_unit_sum = 0; d->ln_unit_n = 0;
}

/* ---- speed estimation ---------------------------------------------------------- */

/* Chooses the unit length that best explains the recent runs (see file header). */
static double fit_unit(const mw_decoder_t *d)
{
    int n = d->hist_n;
    if (n == 0) return d->unit;
    double cand[MW_DEC_HIST * 3 + 1];
    int nc = 0;
    for (int i = 0; i < n; i++) {
        int idx = (d->hist_head - n + i + MW_DEC_HIST * 2) % MW_DEC_HIST;
        double len = d->hist_len[idx];
        cand[nc++] = len;
        cand[nc++] = len / 3.0;
        if (!d->hist_on[idx]) cand[nc++] = len / 7.0;
    }
    cand[nc++] = d->unit;

    double best_u = d->unit, best_cost = 1e30;
    for (int c = 0; c < nc; c++) {
        double u = clampd(cand[c], MIN_UNIT, MAX_UNIT);
        double cost = PRIOR_WEIGHT * sq(log(u / d->unit));
        for (int i = 0; i < n; i++) {
            int idx = (d->hist_head - n + i + MW_DEC_HIST * 2) % MW_DEC_HIST;
            double len = d->hist_len[idx];
            double e = sq(log(len / u));
            double e3 = sq(log(len / (3 * u)));
            if (e3 < e) e = e3;
            if (!d->hist_on[idx]) { double e7 = sq(log(len / (7 * u))); if (e7 < e) e = e7; }
            cost += e < TRUNC_ERR ? e : TRUNC_ERR;
        }
        if (cost < best_cost) { best_cost = cost; best_u = u; }
    }

    /* refine: geometric mean of the runs that fit, each divided by its 1/3/7 */
    double sum = 0; int cnt = 0;
    for (int i = 0; i < n; i++) {
        int idx = (d->hist_head - n + i + MW_DEC_HIST * 2) % MW_DEC_HIST;
        double len = d->hist_len[idx], k = 1, e = sq(log(len / best_u));
        double e3 = sq(log(len / (3 * best_u)));
        if (e3 < e) { e = e3; k = 3; }
        if (!d->hist_on[idx]) { double e7 = sq(log(len / (7 * best_u))); if (e7 < e) { e = e7; k = 7; } }
        if (e < TRUNC_ERR) { sum += log(len / k); cnt++; }
    }
    if (cnt >= 2) best_u = exp(sum / cnt);
    return clampd(best_u, MIN_UNIT, MAX_UNIT);
}

static void note_run(mw_decoder_t *d, int on, double frames)
{
    d->hist_on[d->hist_head] = (unsigned char)on;
    d->hist_len[d->hist_head] = frames;
    d->hist_head = (d->hist_head + 1) % MW_DEC_HIST;
    if (d->hist_n < MW_DEC_HIST) d->hist_n++;
    d->unit = fit_unit(d);
    d->unit_ms = d->unit * d->frame_s * 1000.0;
    d->wpm = 1200.0 / d->unit_ms;
    if (d->hist_n >= 8) { d->ln_unit_sum += log(d->unit); d->ln_unit_n++; }
}

/* ---- letters ---------------------------------------------------------------------- */

static void build_pattern(const mw_decoder_t *d, char *pat, size_t cap)
{
    (void)cap;                                   /* partial[] and pat[] hold >= 17 bytes */
    /* assembly: '-' if the beep is at least dash_at frames long, else '.' */
    uint32_t dash_at = (uint32_t)ceil(DOT_DASH_AT * d->unit);
    mw_beeps_to_pattern(d->cur, (size_t)d->cur_n, dash_at, pat);
}

static void append_char(mw_decoder_t *d, char c)
{
    if (d->text_len + 1 < MW_DEC_MAX_TEXT) { d->text[d->text_len++] = c; d->text[d->text_len] = '\0'; }
}

static void finish_letter(mw_decoder_t *d)
{
    if (!d->letter_open) return;
    char pat[16];
    build_pattern(d, pat, sizeof pat);
    int ch = d->cur_n <= MW_MORSE_MAX_ELEMENTS ? mw_morse_char(pat, strlen(pat)) : 0;
    if (!ch) { ch = MW_UNKNOWN_CHAR; d->unknown_letters++; }
    if (d->space_pending && d->text_len > 0 && d->text[d->text_len - 1] != ' ') {
        append_char(d, ' ');                          /* the word gap that came before this letter */
        d->words++;
    }
    d->space_pending = 0;
    append_char(d, (char)ch);
    d->letters++;
    if (d->log_count == MW_DEC_LOG) memmove(d->log, d->log + 1, (MW_DEC_LOG - 1) * sizeof d->log[0]);
    else d->log_count++;
    mw_dec_letter_t *e = &d->log[d->log_count - 1];
    snprintf(e->pattern, sizeof e->pattern, "%.*s", (int)sizeof e->pattern - 1, pat);
    e->ch = (char)ch;
    d->cur_n = 0; d->letter_open = 0; d->partial[0] = '\0';
}

/* Called with the length of a silence (in frames), both while it is happening
 * and once it ends, so a letter appears as soon as the pause is long enough.
 * A word gap is remembered and the space is written just before the next letter,
 * so the text never ends with a dangling space. */
static void check_silence(mw_decoder_t *d, double frames)
{
    if (frames >= LETTER_GAP_AT * d->unit) finish_letter(d);
    if (frames >= WORD_GAP_AT * d->unit && d->text_len > 0) d->space_pending = 1;
}

static void emit_gap(mw_decoder_t *d, uint64_t frames)
{
    note_run(d, 0, (double)frames);
    check_silence(d, (double)frames);
}

static void emit_beep(mw_decoder_t *d, uint64_t frames)
{
    note_run(d, 1, (double)frames);
    if (d->cur_n < (int)(sizeof d->cur / sizeof d->cur[0])) d->cur[d->cur_n] = frames > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)frames;
    if (d->cur_n < (int)(sizeof d->cur / sizeof d->cur[0])) d->cur_n++;
    d->letter_open = 1;
    d->beeps++;
    build_pattern(d, d->partial, sizeof d->partial);
}

/* ---- the state machine, one 5 ms frame at a time -------------------------------- */

static void flip(mw_decoder_t *d, uint64_t f0)
{
    if (d->on) {                                          /* beep -> silence at f0 */
        uint64_t len = f0 - d->on_start;
        if (len < MIN_BEEP_FRAMES) { d->on = 0; return; } /* noise blip: ignore it  */
        if (d->seen_beep) emit_gap(d, d->gap_len);
        emit_beep(d, len);
        d->seen_beep = 1;
        d->off_start = f0;
        d->on = 0;
    } else {                                              /* silence -> beep at f0 */
        d->gap_len = f0 - d->off_start;
        d->on_start = f0;
        d->on = 1;
    }
}

static void process_frame(mw_decoder_t *d, const int16_t *x)
{
    uint64_t stats[2];
    double power = 0;
    uint32_t n = (uint32_t)d->frame_len;
    mw_signal_stats(x, n, stats);                         /* assembly */
    mw_goertzel_power(x, n, &d->coeff, &power);           /* assembly */
    if (power < 0) power = 0;

    double sumsq = (double)stats[0];
    double rms = sqrt(sumsq / n);
    double amp = 2.0 * sqrt(power) / n;                   /* amplitude of the beep pitch */
    double dom = sumsq > 0 ? 2.0 * power / ((double)n * sumsq) : 0.0;   /* 1 = pure tone */

    /* the remembered loudest beep fades slowly so a quieter sender is still heard */
    d->peak *= exp(-d->frame_s / DECAY_SECONDS);
    int tone_like_on = dom >= d->dom_on;
    if (tone_like_on && amp > d->peak) d->peak = amp;

    double floor_on  = d->amp_min > 0.45 * d->peak ? d->amp_min : 0.45 * d->peak;
    double floor_off = 0.7 * d->amp_min > 0.25 * d->peak ? 0.7 * d->amp_min : 0.25 * d->peak;
    /* in-band background level, learned between beeps (falls fast, rises slowly) */
    if (!d->on) d->noise_amp += (amp - d->noise_amp) * (amp < d->noise_amp ? 0.2 : 0.02);
    int raw = d->on ? (dom >= d->dom_off && amp >= floor_off)
                    : (tone_like_on && amp >= floor_on && amp >= SNR_GATE * d->noise_amp);

    /* 64-frame history in one register (assembly, asm/decoder/bits.asm).  A change of
     * state is confirmed when the newest CONFIRM_FRAMES frames agree on the new value;
     * the change is dated at the first frame of that run. */
    d->bits = mw_bits_push(d->bits, (uint32_t)raw);
    d->activity = (int)mw_bits_popcount(d->bits);
    if (raw != d->on) {
        uint32_t run = mw_bits_run_length(d->bits);
        if (run >= CONFIRM_FRAMES) flip(d, d->fi - run + 1);
    }

    /* display values */
    d->disp_rms = rms > d->disp_rms ? rms : d->disp_rms * 0.985;
    d->rms_dbfs = mw_amp_to_dbfs(d->disp_rms);
    d->tone_dbfs = mw_amp_to_dbfs(amp);
    if (!d->on) {
        d->noise = d->noise < 0 ? rms : d->noise + (rms - d->noise) * 0.02;
        d->noise_dbfs = mw_amp_to_dbfs(d->noise);
    }
    d->tone_on = d->on;
    if (d->on) d->last_tone_fi = d->fi;
    d->fi++;

    if (d->seen_beep && !d->on) check_silence(d, (double)(d->fi - d->off_start));
    d->seconds_fed = (double)d->fi * d->frame_s;
    d->seconds_since_tone = d->seen_beep ? (double)(d->fi - d->last_tone_fi) * d->frame_s : 0.0;
}

void mw_decoder_feed(mw_decoder_t *d, const int16_t *x, size_t n)
{
    while (n) {
        size_t take = d->frame_len - d->fill;
        if (take > n) take = n;
        if (d->fill == 0 && n >= d->frame_len) {          /* fast path: whole frame, no copy */
            process_frame(d, x);
            x += d->frame_len; n -= d->frame_len;
            continue;
        }
        memcpy(d->frame + d->fill, x, take * sizeof *x);
        d->fill += take; x += take; n -= take;
        if (d->fill == d->frame_len) { process_frame(d, d->frame); d->fill = 0; }
    }
}

void mw_decoder_finish(mw_decoder_t *d)
{
    if (d->on) {                                          /* the audio ended during a beep */
        uint64_t len = d->fi - d->on_start;
        if (len >= MIN_BEEP_FRAMES) {
            if (d->seen_beep) emit_gap(d, d->gap_len);
            emit_beep(d, len);
            d->seen_beep = 1;
        }
        d->on = 0; d->tone_on = 0;
    }
    finish_letter(d);
}

int mw_decode_samples(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg,
                      char **text, mw_decoder_t **final_state)
{
    mw_decoder_t *d = mw_decoder_new(cfg);
    if (!d) return MW_ERR_PARAM;
    mw_decoder_feed(d, x, n);
    mw_decoder_finish(d);

    if (d->beeps >= 8) {                                  /* second pass, starting at the learned speed */
        double unit = d->ln_unit_n ? exp(d->ln_unit_sum / d->ln_unit_n) : d->unit;
        double wpm = 1.2 / (unit * d->frame_s);
        mw_dec_cfg_t c2 = *cfg;
        c2.initial_wpm = wpm;
        mw_decoder_t *d2 = mw_decoder_new(&c2);
        if (d2) {
            mw_decoder_feed(d2, x, n);
            mw_decoder_finish(d2);
            mw_decoder_free(d);
            d = d2;
        }
    }
    *text = malloc(d->text_len + 1);
    if (*text) memcpy(*text, d->text, d->text_len + 1);
    if (final_state) *final_state = d; else mw_decoder_free(d);
    return *text ? MW_OK : MW_ERR_MEMORY;
}

double mw_detect_tone_hz(const int16_t *x, size_t n, uint32_t rate)
{
    size_t win = rate / 10, hop = rate / 20;            /* 100 ms windows */
    if (rate < 8000 || n < win) return 0.0;
    size_t best_pos = 0;
    uint64_t best_e = 0, st[2];
    for (size_t pos = 0; pos + win <= n; pos += hop) {
        mw_signal_stats(x + pos, win, st);              /* assembly */
        if (st[0] > best_e) { best_e = st[0]; best_pos = pos; }
    }
    if (sqrt((double)best_e / win) < 8.0) return 0.0;   /* essentially silence */

    double fmax = 2500.0 < rate / 2.5 ? 2500.0 : rate / 2.5;
    int steps = (int)((fmax - MW_MIN_TONE_HZ) / 10.0) + 1;
    double *pw = calloc((size_t)steps, sizeof *pw);
    if (!pw) return 0.0;
    int bi = 0;
    for (int i = 0; i < steps; i++) {
        double f = MW_MIN_TONE_HZ + 10.0 * i;
        double coeff = 2.0 * cos(2.0 * 3.14159265358979323846 * f / rate), p = 0;
        mw_goertzel_power(x + best_pos, (uint32_t)win, &coeff, &p);   /* assembly */
        pw[i] = p;
        if (p > pw[bi]) bi = i;
    }
    double f = MW_MIN_TONE_HZ + 10.0 * bi;
    if (bi > 0 && bi + 1 < steps) {                     /* parabolic refinement */
        double a = pw[bi - 1], b = pw[bi], c = pw[bi + 1], den = a - 2 * b + c;
        if (den < 0) f += 10.0 * 0.5 * (a - c) / den;
    }
    free(pw);
    return f;
}
