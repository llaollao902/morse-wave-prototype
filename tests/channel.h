/* channel.h -- software model of the acoustic channel and of a human operator,
 * used only by the tests.  Everything here is SIMULATION: it stands in for the
 * speaker, the room, the microphone and a person pressing a key.  It is not
 * used by the real program.
 */
#ifndef MW_CHANNEL_H
#define MW_CHANNEL_H

#include "test_util.h"
#include "encoder.h"
#include "decoder.h"
#include "morse.h"
#include <ctype.h>

static inline int16_t ch_clip(double v)
{
    return (int16_t)(v > 32767.0 ? 32767 : v < -32768.0 ? -32768 : lrint(v));
}

/* Band-limited (Lanczos-3) resampler: out[i] = in(i * step).  step = 44100/48000
 * turns a 44.1 kHz recording into what a 48 kHz sound card would capture; a step
 * of 1/(1+ppm*1e-6) models a sample clock that runs ppm faster. */
static inline int16_t *ch_resample(const int16_t *in, size_t n, double step, size_t *out_n)
{
    size_t m = (size_t)((double)(n - 4) / step);
    int16_t *out = malloc(m * sizeof *out);
    for (size_t i = 0; i < m; i++) {
        double pos = (double)i * step;
        long p0 = (long)floor(pos);
        double frac = pos - (double)p0, acc = 0.0;
        for (int k = -2; k <= 3; k++) {
            long idx = p0 + k;
            if (idx < 0 || (size_t)idx >= n) continue;
            double x = (double)k - frac;
            double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
            double lz = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x / 3.0) / (M_PI * x / 3.0);
            acc += in[idx] * sinc * (fabs(x) < 3.0 ? lz : 0.0);
        }
        out[i] = ch_clip(acc);
    }
    *out_n = m;
    return out;
}

static inline void ch_gain(int16_t *x, size_t n, double g)
{
    for (size_t i = 0; i < n; i++) x[i] = ch_clip(x[i] * g);
}

/* White Gaussian noise whose RMS is `rms` (int16 units). */
static inline void ch_noise(int16_t *x, size_t n, double rms)
{
    for (size_t i = 0; i < n; i++) x[i] = ch_clip(x[i] + rms * rnd_gauss());
}

/* RMS of the non-silent part of a signal. */
static inline double ch_rms(const int16_t *x, size_t n)
{
    double s = 0; size_t c = 0;
    for (size_t i = 0; i < n; i++) if (x[i]) { s += (double)x[i] * x[i]; c++; }
    return c ? sqrt(s / c) : 0.0;
}

/* Multi-tap echo: y[i] = x[i] + sum g_k * x[i - d_k]  (room reverberation). */
static inline void ch_echo(int16_t *x, size_t n, const int *delay, const double *gain, int taps)
{
    int16_t *src = malloc(n * sizeof *src);
    memcpy(src, x, n * sizeof *src);
    for (size_t i = 0; i < n; i++) {
        double v = src[i];
        for (int t = 0; t < taps; t++)
            if (i >= (size_t)delay[t]) v += gain[t] * src[i - (size_t)delay[t]];
        x[i] = ch_clip(v);
    }
    free(src);
}

/* Crude speaker/microphone band-limiting: 1-pole high-pass and low-pass. */
static inline void ch_bandlimit(int16_t *x, size_t n, double fs, double hp_hz, double lp_hz)
{
    double a_hp = exp(-2.0 * M_PI * hp_hz / fs), a_lp = exp(-2.0 * M_PI * lp_hz / fs);
    double hp_y = 0, hp_x = 0, lp_y = 0;
    for (size_t i = 0; i < n; i++) {
        double in = x[i];
        hp_y = a_hp * (hp_y + in - hp_x); hp_x = in;           /* high-pass */
        lp_y = (1.0 - a_lp) * hp_y + a_lp * lp_y;              /* low-pass  */
        x[i] = ch_clip(lp_y);
    }
}

static inline void ch_dc(int16_t *x, size_t n, int offset)
{
    for (size_t i = 0; i < n; i++) x[i] = ch_clip(x[i] + offset);
}

/* A steady interfering tone (hum, a whistle, another beeper). */
static inline void ch_add_tone(int16_t *x, size_t n, double fs, double hz, double amp)
{
    for (size_t i = 0; i < n; i++) x[i] = ch_clip(x[i] + amp * sin(2.0 * M_PI * hz * (double)i / fs));
}

/* ---- text helpers ------------------------------------------------------------------- */

/* What the decoder should output for `text`: upper case, unsupported characters
 * removed, runs of white space collapsed to single spaces, no leading/trailing space. */
static inline char *expected_text(const char *text)
{
    char *out = malloc(strlen(text) + 1);
    size_t o = 0; int space = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') { space = 1; continue; }
        if (!mw_morse_pattern(*p)) continue;
        if (space && o) out[o++] = ' ';
        space = 0;
        out[o++] = (char)toupper(*p);
    }
    out[o] = '\0';
    return out;
}

static inline size_t edit_distance(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    size_t *prev = malloc((lb + 1) * sizeof *prev), *cur = malloc((lb + 1) * sizeof *cur);
    for (size_t j = 0; j <= lb; j++) prev[j] = j;
    for (size_t i = 1; i <= la; i++) {
        cur[0] = i;
        for (size_t j = 1; j <= lb; j++) {
            size_t sub = prev[j - 1] + (a[i - 1] != b[j - 1]);
            size_t del = prev[j] + 1, ins = cur[j - 1] + 1;
            size_t m = sub < del ? sub : del;
            cur[j] = m < ins ? m : ins;
        }
        size_t *t = prev; prev = cur; cur = t;
    }
    size_t r = prev[lb];
    free(prev); free(cur);
    return r;
}

/* Encode `text` with the real encoder, push it through `impair`, decode it. */
static inline char *decode_default(const int16_t *x, size_t n, uint32_t rate, double tone, int sens)
{
    mw_dec_cfg_t dc;
    mw_dec_cfg_default(&dc);
    dc.rate = rate; dc.tone_hz = tone; dc.sensitivity = sens;
    char *t = NULL;
    if (mw_decode_samples(x, n, &dc, &t, NULL) != MW_OK) return NULL;
    return t;
}

/* ---- a person at a key ----------------------------------------------------------------- */

typedef struct { int down; double ms; } key_ev_t;

/* Key timeline for `text`: each beep/gap length is the ideal one multiplied by a
 * log-normal factor exp(N(0, sigma)); the speed also drifts by +-drift (fraction). */
static inline int human_keying(const char *text, double wpm, double sigma, double drift,
                               key_ev_t *ev, int cap)
{
    char *notation = malloc(strlen(text) * 8 + 16);
    mw_morse_encode(text, notation, strlen(text) * 8 + 16, NULL, NULL, 0);
    int n = 0, count = 0;
    double u0 = mw_unit_seconds(wpm) * 1000.0;
    size_t len = strlen(notation);
    #define JIT() exp(sigma * rnd_gauss())
    for (size_t i = 0; i < len; i++) {
        double u = u0 * (1.0 + drift * sin(0.37 * count));
        char c = notation[i];
        if (c == '.' || c == '-') {
            if (n + 2 >= cap) break;
            ev[n].down = 1; ev[n].ms = (c == '.' ? 1.0 : 3.0) * u * JIT(); n++;
            count++;
            size_t j = i + 1;
            if (j >= len) break;
            if (notation[j] == '.' || notation[j] == '-') { ev[n].down = 0; ev[n].ms = u * JIT(); n++; }
            else {
                int word = 0;
                while (j < len && (notation[j] == ' ' || notation[j] == '/')) { if (notation[j] == '/') word = 1; j++; }
                ev[n].down = 0; ev[n].ms = (word ? 7.0 : 3.0) * u * JIT(); n++;
                i = j - 1;
            }
        }
    }
    #undef JIT
    free(notation);
    return n;
}

/* Audio produced by a tone generator whose key follows `ev` (hand keying with fades). */
static inline int16_t *render_key(const key_ev_t *ev, int n, uint32_t rate, double hz, double vol,
                                  double lead_s, double tail_s, size_t *out_n)
{
    double total_ms = (lead_s + tail_s) * 1000.0;
    for (int i = 0; i < n; i++) total_ms += ev[i].ms;
    size_t cap = (size_t)(total_ms * rate / 1000.0) + rate;
    int16_t *out = malloc(cap * sizeof *out);
    double phase = 0, gain = 0, step = 1.0 / (0.005 * rate);     /* 5 ms linear fade in/out */
    size_t pos = 0;
    #define EMIT(ms_, down_) do { double target_ = (down_) ? 1.0 : 0.0; \
        size_t k_ = (size_t)((ms_) * rate / 1000.0 + 0.5); \
        if (pos + k_ > cap) k_ = cap - pos; \
        for (size_t i_ = 0; i_ < k_; i_++) { \
            if (gain < target_) { gain += step; if (gain > target_) gain = target_; } \
            else if (gain > target_) { gain -= step; if (gain < target_) gain = target_; } \
            out[pos + i_] = (int16_t)lrint(32767.0 * vol * gain * sin(phase)); \
            phase += 2 * M_PI * hz / rate; } \
        pos += k_; } while (0)
    EMIT(lead_s * 1000.0, 0);
    for (int i = 0; i < n; i++) EMIT(ev[i].ms, ev[i].down);
    EMIT(tail_s * 1000.0, 0);
    #undef EMIT
    *out_n = pos;
    return out;
}

#endif
