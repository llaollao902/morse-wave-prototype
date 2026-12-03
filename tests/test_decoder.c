/* test_decoder.c -- the Morse decoder against the real encoder and a simulated channel. */
#include "channel.h"

static int g_cases, g_exact;

/* Encode `text`, apply nothing, decode; returns the edit distance to the expected text. */
static size_t roundtrip(const char *text, mw_enc_cfg_t cfg, int sens, const char *label, int require_exact)
{
    int16_t *x; size_t n;
    if (mw_encode_text(text, &cfg, &x, &n, NULL) != MW_OK) { CHECK(0, "%s: encode failed", label); return 999; }
    char *got = decode_default(x, n, cfg.rate, cfg.tone_hz, sens);
    char *want = expected_text(text);
    size_t d = got ? edit_distance(got, want) : 999;
    g_cases++;
    if (d == 0) g_exact++;
    if (require_exact) CHECK(d == 0, "%s: got \"%.70s\" want \"%.70s\"", label, got ? got : "(null)", want);
    free(got); free(want); free(x);
    return d;
}

static const char *MSGS[] = {
    "SOS",
    "HELLO WORLD",
    "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789",
    "CMSC 131: SPECIAL TOPICS (MORSE)",
    "Meet me at 9:30, bring the report!",
};

static void test_speeds(void)
{
    double wpms[] = { 5, 8, 10, 12, 15, 20, 25, 30, 40 };
    for (size_t w = 0; w < sizeof wpms / sizeof wpms[0]; w++)
        for (size_t m = 0; m < sizeof MSGS / sizeof MSGS[0]; m++) {
            mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = wpms[w];
            char label[64]; snprintf(label, sizeof label, "%.0f WPM msg %zu", wpms[w], m);
            roundtrip(MSGS[m], c, 5, label, 1);
        }
}

static void test_all_characters(void)
{
    char all[256] = "";
    for (int ch = 33; ch < 127; ch++) if (mw_morse_pattern(ch) && !islower(ch)) {
        size_t l = strlen(all);
        all[l] = (char)ch; all[l + 1] = ' '; all[l + 2] = 0;
    }
    mw_enc_cfg_t c; mw_enc_cfg_default(&c);
    roundtrip(all, c, 5, "every supported character", 1);
    roundtrip("a.b,c?d'e!f/g(h)i&j:k;l=m+n-o_p\"q$r@s", c, 5, "punctuation run together with letters", 1);
}

static void test_long_message(void)
{
    char *text = malloc(2001);
    const char *alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,?";
    size_t o = 0;
    while (o < 2000) {
        int wl = 2 + (int)(rnd32() % 7);
        for (int i = 0; i < wl && o < 1990; i++) text[o++] = alpha[rnd32() % strlen(alpha)];
        text[o++] = ' ';
    }
    text[o] = 0;
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = 25;
    roundtrip(text, c, 5, "2000-character random message", 1);
    free(text);
}

static void test_rates_and_tones(void)
{
    uint32_t rates[] = { 8000, 16000, 22050, 44100, 48000, 96000 };
    for (size_t r = 0; r < sizeof rates / sizeof rates[0]; r++) {
        mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.rate = rates[r];
        char label[64]; snprintf(label, sizeof label, "sample rate %u", rates[r]);
        roundtrip("CQ CQ DE CMSC131", c, 5, label, 1);
    }
    double tones[] = { 400, 600, 800, 1000, 1500, 2000, 2400 };
    for (size_t t = 0; t < sizeof tones / sizeof tones[0]; t++) {
        mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.tone_hz = tones[t];
        char label[64]; snprintf(label, sizeof label, "tone %.0f Hz", tones[t]);
        roundtrip("CQ CQ DE CMSC131", c, 5, label, 1);
        /* automatic pitch detection */
        int16_t *x; size_t n;
        mw_encode_text("CQ CQ", &c, &x, &n, NULL);
        double hz = mw_detect_tone_hz(x, n, c.rate);
        CHECK(fabs(hz - tones[t]) < 12.0, "detected %.1f Hz for a %.0f Hz tone", hz, tones[t]);
        free(x);
    }
    int16_t silence[44100] = { 0 };
    CHECK(mw_detect_tone_hz(silence, 44100, 44100) == 0.0, "no tone in silence");
}

static void test_volume_and_distortion(void)
{
    double vols[] = { 0.03, 0.05, 0.1, 0.3, 1.0 };
    for (size_t v = 0; v < sizeof vols / sizeof vols[0]; v++) {
        mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.volume = vols[v];
        char label[64]; snprintf(label, sizeof label, "volume %.2f", vols[v]);
        roundtrip("THE QUICK BROWN FOX", c, 5, label, 1);
    }
    const char *text = "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG";
    char *want = expected_text(text);
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = 15;
    int16_t *clean; size_t n;
    mw_encode_text(text, &c, &clean, &n, NULL);
    int16_t *x = malloc(n * sizeof *x);

    #define TRY(label, setup) do { memcpy(x, clean, n * sizeof *x); setup; \
        char *got = decode_default(x, n, c.rate, c.tone_hz, 5); \
        CHECK(got && !strcmp(got, want), "%s: got \"%.60s\"", label, got ? got : "(null)"); free(got); } while (0)

    TRY("DC offset 4000", ch_dc(x, n, 4000));
    TRY("clipped / square-ish (gain x6)", ch_gain(x, n, 6.0));
    TRY("speaker+mic band limit 300-3000 Hz", ch_bandlimit(x, n, c.rate, 300, 3000));
    TRY("50 Hz mains hum (amp 6000)", ch_add_tone(x, n, c.rate, 50, 6000));
    TRY("interfering 1300 Hz tone at -9 dB", ch_add_tone(x, n, c.rate, 1300, 7000));
    { int d[] = { 441, 1323, 3969 }; double g[] = { 0.4, 0.25, 0.15 };
      TRY("room echo (10, 30, 90 ms)", ch_echo(x, n, d, g, 3)); }
    { int d[] = { 1323, 2646 }; double g[] = { 0.4, 0.25 };
      TRY("echo (30 ms at -8 dB, 60 ms at -12 dB)", ch_echo(x, n, d, g, 2)); }
    { int d[] = { 2205, 4410 }; double g[] = { 0.5, 0.35 };
      memcpy(x, clean, n * sizeof *x); ch_echo(x, n, d, g, 2);
      char *got = decode_default(x, n, c.rate, c.tone_hz, 5);
      printf("  extreme echo (50 ms at -6 dB, 100 ms at -9 dB), reported only: %zu errors\n", got ? edit_distance(got, want) : 999);
      free(got); }
    TRY("quiet (gain 0.05) with noise rms 40", (ch_gain(x, n, 0.05), ch_noise(x, n, 40)));

    /* receiver sound card at 48 kHz, and clocks that disagree by +-0.1 % */
    size_t m;
    int16_t *y = ch_resample(clean, n, 44100.0 / 48000.0, &m);
    char *got = decode_default(y, m, 48000, c.tone_hz, 5);
    CHECK(got && !strcmp(got, want), "recorded at 48 kHz: \"%.60s\"", got ? got : "(null)");
    free(got); free(y);
    double steps[] = { 1.001, 0.999 };
    for (int i = 0; i < 2; i++) {
        y = ch_resample(clean, n, steps[i], &m);
        got = decode_default(y, m, 44100, c.tone_hz, 5);
        CHECK(got && !strcmp(got, want), "clock error %+.1f%%: \"%.60s\"", (steps[i] - 1) * 100, got ? got : "(null)");
        free(got); free(y);
    }
    free(x); free(clean); free(want);
}

/* Everything at once: what two laptops across a desk might look like. */
static void test_combined_channel(void)
{
    const char *text = "CMSC 131 SPECIAL TOPICS: MORSE CODE OVER SOUND (DEMO)";
    char *want = expected_text(text);
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = 15;
    int16_t *clean; size_t n;
    mw_encode_text(text, &c, &clean, &n, NULL);
    int ok = 0, trials = 10;
    size_t worst = 0;
    for (int t = 0; t < trials; t++) {
        int16_t *x = malloc(n * sizeof *x);
        memcpy(x, clean, n * sizeof *x);
        ch_bandlimit(x, n, c.rate, 400, 3500);                 /* small speaker and microphone      */
        int d[] = { 882, 2205 }; double g[] = { 0.3, 0.15 };
        ch_echo(x, n, d, g, 2);                                /* desk / room reflections           */
        ch_gain(x, n, 0.08);                                   /* quiet: far from the microphone    */
        ch_noise(x, n, 90);                                    /* room noise                        */
        ch_add_tone(x, n, c.rate, 100, 400);                   /* hum                               */
        size_t m;
        int16_t *y = ch_resample(x, n, 44100.0 / 48000.0 * (1.0 + (t - 5) * 2e-4), &m);   /* 48 kHz card, clock error */
        char *got = decode_default(y, m, 48000, c.tone_hz, 5);
        size_t e = got ? edit_distance(got, want) : 999;
        ok += e == 0;
        if (e > worst) worst = e;
        free(got); free(y); free(x);
    }
    printf("  combined channel (band limit, echo, quiet, noise, hum, 48 kHz card, clock error): %d/%d exact, worst %zu errors\n", ok, trials, worst);
    CHECK(ok == trials, "combined channel: only %d/%d exact", ok, trials);
    free(clean); free(want);
}

/* How much noise can it take?  Reported, and the comfortable levels are asserted. */
static void test_noise(void)
{
    const char *text = "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789";
    char *want = expected_text(text);
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = 15;
    int16_t *clean; size_t n;
    mw_encode_text(text, &c, &clean, &n, NULL);
    double sig_rms = 32767.0 * c.volume / sqrt(2.0);
    int16_t *x = malloc(n * sizeof *x);
    printf("  noise tolerance (white noise, per-sample SNR; edit distance to the message):\n");
    double snrs[] = { 30, 20, 10, 5, 0, -3, -6, -9, -12 };
    for (size_t i = 0; i < sizeof snrs / sizeof snrs[0]; i++) {
        size_t worst = 0;
        for (int trial = 0; trial < 5; trial++) {
            memcpy(x, clean, n * sizeof *x);
            ch_noise(x, n, sig_rms / pow(10.0, snrs[i] / 20.0));
            char *got = decode_default(x, n, c.rate, c.tone_hz, 5);
            size_t d = got ? edit_distance(got, want) : 999;
            if (d > worst) worst = d;
            free(got);
        }
        printf("    SNR %+4.0f dB : worst of 5 runs = %zu errors\n", snrs[i], worst);
        if (snrs[i] >= -6) CHECK(worst == 0, "SNR %.0f dB should decode exactly (worst %zu errors)", snrs[i], worst);
    }
    free(x); free(clean); free(want);
}

static void test_speed_change_and_prior(void)
{
    /* first half at 10 WPM, second half at 16 WPM, in one recording */
    mw_enc_cfg_t a, b;
    mw_enc_cfg_default(&a); mw_enc_cfg_default(&b);
    a.tail_s = 1.5; b.lead_s = 0;
    int16_t *xa, *xb; size_t na, nb;
    a.wpm = 10; b.wpm = 16;
    mw_encode_text("CQ CQ CQ DE STATION ONE", &a, &xa, &na, NULL);
    mw_encode_text("NOW A MUCH FASTER MESSAGE", &b, &xb, &nb, NULL);
    int16_t *x = malloc((na + nb) * sizeof *x);
    memcpy(x, xa, na * sizeof *x); memcpy(x + na, xb, nb * sizeof *x);
    char *got = decode_default(x, na + nb, 44100, 800, 5);
    /* the single letter at the moment of the change may be misread, everything else must be right */
    CHECK(got && edit_distance(got, "CQ CQ CQ DE STATION ONE NOW A MUCH FASTER MESSAGE") <= 1 &&
          !strncmp(got, "CQ CQ CQ DE STATION ONE ", 24) && strstr(got, "A MUCH FASTER MESSAGE"),
          "speed change 10 -> 16 WPM: \"%s\"", got ? got : "(null)");
    free(got); free(x); free(xa); free(xb);

    /* A live decoder only has a guess for the speed at the start.  Far from the guess,
     * the first letters can be wrong, but it settles within a few letters... */
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.wpm = 6;
    int16_t *s; size_t n;
    mw_encode_text("THE QUICK BROWN FOX", &c, &s, &n, NULL);
    mw_dec_cfg_t dc; mw_dec_cfg_default(&dc);
    mw_decoder_t *d = mw_decoder_new(&dc);                    /* guess: 15 WPM */
    mw_decoder_feed(d, s, n); mw_decoder_finish(d);
    size_t dist = edit_distance(d->text, "THE QUICK BROWN FOX");
    printf("  live decode of 6 WPM with a 15 WPM guess: \"%s\" (%zu errors)\n", d->text, dist);
    CHECK(dist <= 6, "live decoder far from its speed guess: %zu errors", dist);
    CHECK(strstr(d->text, "BROWN FOX") != NULL || strstr(d->text, "FOX") != NULL, "settles to the right speed");
    mw_decoder_free(d);
    /* ... while the whole-file decoder (two passes) gets it exactly. */
    got = decode_default(s, n, 44100, 800, 5);
    CHECK(got && !strcmp(got, "THE QUICK BROWN FOX"), "file decode of 6 WPM: \"%s\"", got ? got : "(null)");
    free(got);
    /* with the right speed guess the live decoder is exact too */
    dc.initial_wpm = 6;
    d = mw_decoder_new(&dc);
    mw_decoder_feed(d, s, n); mw_decoder_finish(d);
    CHECK(!strcmp(d->text, "THE QUICK BROWN FOX"), "live decode with the right guess: \"%s\"", d->text);
    mw_decoder_free(d);
    free(s);
}

static void test_streaming(void)
{
    const char *text = "STREAMING IN ODD SIZED BLOCKS 12345";
    mw_enc_cfg_t c; mw_enc_cfg_default(&c);
    int16_t *x; size_t n;
    mw_encode_text(text, &c, &x, &n, NULL);
    mw_dec_cfg_t dc; mw_dec_cfg_default(&dc);
    mw_decoder_t *a = mw_decoder_new(&dc), *b = mw_decoder_new(&dc);
    mw_decoder_feed(a, x, n); mw_decoder_finish(a);
    size_t i = 0;
    while (i < n) {
        size_t k = 1 + rnd32() % 5000;
        if (k > n - i) k = n - i;
        mw_decoder_feed(b, x + i, k);
        i += k;
    }
    mw_decoder_finish(b);
    CHECK(!strcmp(a->text, text), "one-shot: \"%s\"", a->text);
    CHECK(!strcmp(a->text, b->text), "random block sizes give the same text: \"%s\"", b->text);
    CHECK(a->beeps == b->beeps && a->letters == b->letters, "same counts");
    CHECK(a->seconds_fed > 0 && fabs(a->seconds_fed - (double)n / c.rate) < 0.01, "seconds_fed %.3f", a->seconds_fed);

    /* single-sample feeding */
    mw_decoder_t *s = mw_decoder_new(&dc);
    for (size_t j = 0; j < 44100 * 6 && j < n; j++) mw_decoder_feed(s, x + j, 1);
    CHECK(s->beeps > 0, "sample-by-sample feeding works");
    mw_decoder_free(s);

    /* letters appear while listening (before the next beep or the end of the audio) */
    mw_enc_cfg_t c2 = c; c2.tail_s = 0; c2.lead_s = 0.5;
    int16_t *y; size_t m;
    mw_encode_text("HI", &c2, &y, &m, NULL);
    mw_decoder_t *l = mw_decoder_new(&dc);
    size_t half = m / 2;
    mw_decoder_feed(l, y, m);                                 /* audio ends right after the I */
    CHECK(l->text_len == 1 && l->text[0] == 'H', "H appears before the next beep: \"%s\" partial '%s'", l->text, l->partial);
    int16_t quiet[44100 / 2] = { 0 };
    mw_decoder_feed(l, quiet, 44100 / 2);                     /* half a second of silence */
    CHECK(!strcmp(l->text, "HI"), "letter is emitted after a pause, without finish(): \"%s\"", l->text);
    mw_decoder_feed(l, quiet, 44100 / 2);
    mw_decoder_feed(l, quiet, 44100 / 2);
    mw_decoder_reset(l);
    CHECK(l->text_len == 0 && l->beeps == 0, "reset clears the text");
    (void)half;
    mw_decoder_free(l); mw_decoder_free(a); mw_decoder_free(b); free(x); free(y);
}

static void test_robustness(void)
{
    mw_dec_cfg_t dc; mw_dec_cfg_default(&dc);
    mw_decoder_t *d;
    /* silence and noise: no beeps, no text, no crash */
    static int16_t buf[44100 * 20];
    size_t n = sizeof buf / sizeof buf[0];
    memset(buf, 0, sizeof buf);
    d = mw_decoder_new(&dc); mw_decoder_feed(d, buf, n); mw_decoder_finish(d);
    CHECK(d->beeps == 0 && d->text_len == 0, "silence decodes to nothing");
    mw_decoder_free(d);
    ch_noise(buf, n, 300);
    d = mw_decoder_new(&dc); mw_decoder_feed(d, buf, n); mw_decoder_finish(d);
    CHECK(d->beeps == 0 && d->text_len == 0, "noise only (rms 300): %u beeps, text \"%.20s\"", d->beeps, d->text);
    mw_decoder_free(d);
    memset(buf, 0, sizeof buf);
    ch_add_tone(buf, n, 44100, 1500, 12000);
    ch_noise(buf, n, 200);
    d = mw_decoder_new(&dc); mw_decoder_feed(d, buf, n); mw_decoder_finish(d);
    CHECK(d->beeps == 0, "a steady tone at another pitch is ignored (%u beeps)", d->beeps);
    mw_decoder_free(d);
    memset(buf, 0, sizeof buf);
    ch_add_tone(buf, n, 44100, 800, 12000);
    d = mw_decoder_new(&dc); mw_decoder_feed(d, buf, n); mw_decoder_finish(d);
    CHECK(d->beeps <= 1, "a never-ending beep is at most one beep (%u)", d->beeps);
    mw_decoder_free(d);

    /* impossible patterns are shown as '#', not dropped or crashed on */
    key_ev_t ev[64]; int k = 0;
    for (int i = 0; i < 8; i++) { ev[k].down = 1; ev[k++].ms = 80; ev[k].down = 0; ev[k++].ms = 80; }
    ev[k - 1].ms = 240;                                           /* 8 dots = error prosign, no letter */
    for (int i = 0; i < 9; i++) { ev[k].down = 1; ev[k++].ms = 80; ev[k].down = 0; ev[k++].ms = 80; }
    ev[k - 1].ms = 560;                                           /* word gap */
    ev[k].down = 1; ev[k++].ms = 80; ev[k].down = 0; ev[k++].ms = 560;                  /* E */
    size_t m;
    int16_t *x = render_key(ev, k, 44100, 800, 0.6, 1.0, 1.0, &m);
    char *got = decode_default(x, m, 44100, 800, 5);
    CHECK(got && !strcmp(got, "## E"), "unknown patterns: \"%s\"", got ? got : "(null)");
    free(got); free(x);

    /* audio that stops in the middle of a beep */
    mw_enc_cfg_t c; mw_enc_cfg_default(&c); c.tail_s = 0;
    int16_t *y; size_t ny;
    mw_encode_text("SOS", &c, &y, &ny, NULL);
    got = decode_default(y, ny - 1000, 44100, 800, 5);            /* cut inside the last beep */
    CHECK(got && !strcmp(got, "SOS"), "truncated recording: \"%s\"", got ? got : "(null)");
    free(got);
    got = decode_default(y, 100, 44100, 800, 5);
    CHECK(got && got[0] == '\0', "recording shorter than one frame");
    free(got);
    free(y);

    /* bad configuration */
    mw_dec_cfg_t bad = dc;
    bad.rate = 100;      CHECK(mw_decoder_new(&bad) == NULL, "rate too low");
    bad = dc; bad.tone_hz = 10;      CHECK(mw_decoder_new(&bad) == NULL, "tone too low");
    bad = dc; bad.sensitivity = 0;   CHECK(mw_decoder_new(&bad) == NULL, "sensitivity 0");
    bad = dc; bad.sensitivity = 10;  CHECK(mw_decoder_new(&bad) == NULL, "sensitivity 10");
}

int main(void)
{
    TEST_BEGIN("decoder");
    test_speeds();
    test_all_characters();
    test_long_message();
    test_rates_and_tones();
    test_volume_and_distortion();
    test_combined_channel();
    test_noise();
    test_speed_change_and_prior();
    test_streaming();
    test_robustness();
    printf("  %d/%d round trips exact\n", g_exact, g_cases);
    TEST_END();
}
