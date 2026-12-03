/* test_encoder.c -- text -> Morse audio: timing, tone, fades, WAV files, errors. */
#include "test_util.h"
#include "encoder.h"
#include "morse.h"
#include "audio.h"
#include "asm_interface.h"

/* Is the unit-sized slot k (starting at `start`) a beep (rms > 0) or exact silence? */
static int slot_has_tone(const int16_t *x, size_t start, size_t unit, size_t k)
{
    size_t a = start + k * unit;
    for (size_t i = a + unit / 4; i < a + unit * 3 / 4; i++) if (x[i]) return 1;
    return 0;
}

static void test_timing(void)
{
    mw_enc_cfg_t c;
    mw_enc_cfg_default(&c);
    c.wpm = 15; c.lead_s = 1.0; c.tail_s = 0.5;
    size_t unit = (size_t)llround(1.2 / 15 * c.rate);
    CHECK(unit == 3528, "unit = %zu", unit);

    /* "A" = .-  :  dot(1) gap(1) dash(3) = 5 units */
    int16_t *x; size_t n;
    int rc = mw_encode_text("A", &c, &x, &n, NULL);
    CHECK(rc == MW_OK, "encode A: %d", rc);
    size_t lead = c.rate, tail = c.rate / 2;
    CHECK(n == lead + 5 * unit + tail, "A length %zu, want %zu", n, lead + 5 * unit + tail);
    int pattern[5] = { 1, 0, 1, 1, 1 };
    for (size_t k = 0; k < 5; k++)
        CHECK(slot_has_tone(x, lead, unit, k) == pattern[k], "A slot %zu", k);
    for (size_t i = 0; i < lead; i++) if (x[i]) { CHECK(0, "lead-in not silent at %zu", i); break; }
    for (size_t i = n - tail; i < n; i++) if (x[i]) { CHECK(0, "tail not silent at %zu", i); break; }

    /* beeps start and end at zero (no click) and reach the requested volume */
    CHECK(x[lead] == 0, "beep starts at zero (%d)", x[lead]);
    CHECK(x[lead + unit - 1] == 0, "beep ends at zero (%d)", x[lead + unit - 1]);
    int peak = 0;
    for (size_t i = lead; i < lead + 5 * unit; i++) if (abs(x[i]) > peak) peak = abs(x[i]);
    CHECK(abs(peak - (int)lrint(32767 * c.volume)) < 60, "peak %d vs %d", peak, (int)lrint(32767 * c.volume));
    int ramp_ok = 1;                                         /* amplitude grows over the first 5 ms */
    int prev = 0;
    for (size_t i = lead + 20; i < lead + 200; i += 20) {
        int m = 0;
        for (size_t j = i; j < i + 20; j++) if (abs(x[j]) > m) m = abs(x[j]);
        if (m < prev) ramp_ok = 0;
        prev = m;
    }
    CHECK(ramp_ok, "fade-in is monotonic");

    /* the tone is at 800 Hz */
    double c800 = 2 * cos(2 * M_PI * 800.0 / c.rate), c900 = 2 * cos(2 * M_PI * 900.0 / c.rate), p8, p9;
    mw_goertzel_power(x + lead + unit / 4 * 0 + 300, 2000, &c800, &p8);
    mw_goertzel_power(x + lead + 300, 2000, &c900, &p9);
    CHECK(p9 < p8 * 0.01, "tone is at 800 Hz (p800 %g, p900 %g)", p8, p9);
    free(x);

    /* letter gap (3 units), word gap (7 units): "E E" and "EE" -> "E / E" and "E E" */
    mw_encode_text("E E", &c, &x, &n, NULL);
    CHECK(n == lead + (1 + 7 + 1) * unit + tail, "E E length %zu", n);
    free(x);
    mw_enc_cfg_t c2 = c;
    int16_t *y; size_t m;
    char note[64];
    mw_morse_encode("EE", note, sizeof note, NULL, NULL, 0);
    CHECK(!strcmp(note, ". ."), "EE notation '%s'", note);
    mw_render_notation(note, &c2, &y, &m, NULL);
    CHECK(m == lead + (1 + 3 + 1) * unit + tail, "EE length %zu", m);
    free(y);

    /* the standard 50-unit word: "PARIS PARIS" = 93 units */
    mw_enc_cfg_t c3 = c;
    c3.wpm = 20; c3.lead_s = 0; c3.tail_s = 0;
    size_t u20 = (size_t)llround(1.2 / 20 * c3.rate);
    mw_encode_text("PARIS PARIS", &c3, &x, &n, NULL);
    CHECK(n == 93 * u20, "PARIS PARIS: %zu samples, want %zu", n, 93 * u20);
    free(x);
}

static void test_rates_and_report(void)
{
    uint32_t rates[] = { 8000, 16000, 22050, 44100, 48000, 96000 };
    for (size_t r = 0; r < sizeof rates / sizeof rates[0]; r++) {
        mw_enc_cfg_t c;
        mw_enc_cfg_default(&c);
        c.rate = rates[r];
        int16_t *x; size_t n; mw_enc_report_t rep;
        int rc = mw_encode_text("CQ DX", &c, &x, &n, &rep);
        CHECK(rc == MW_OK, "rate %u: %d", rates[r], rc);
        if (rc == MW_OK) {
            double secs = (double)n / rates[r];
            CHECK(fabs(secs - rep.seconds) < 1e-9 && secs > 3, "rate %u: %.2f s", rates[r], secs);
            CHECK(rep.characters == 4 && rep.skipped == 0 && rep.beeps == 15, "report: chars %zu beeps %zu", rep.characters, rep.beeps);
            free(x);
        }
        free(rep.notation);
    }
    mw_enc_cfg_t c;
    mw_enc_cfg_default(&c);
    int16_t *x; size_t n; mw_enc_report_t rep;
    mw_encode_text("A#B%", &c, &x, &n, &rep);
    CHECK(rep.characters == 2 && rep.skipped == 2, "chars %zu skipped %zu", rep.characters, rep.skipped);
    CHECK(rep.beeps == 2 + 4, "beeps %zu", rep.beeps);          /* .- and -... */
    CHECK(!strcmp(rep.notation, ".- -..."), "notation '%s'", rep.notation);
    CHECK(strchr(rep.skipped_list, '#') && strchr(rep.skipped_list, '%'), "skipped list '%s'", rep.skipped_list);
    free(x); free(rep.notation);
}

static void test_errors(void)
{
    mw_enc_cfg_t c;
    mw_enc_cfg_default(&c);
    int16_t *x = NULL; size_t n = 0;
    mw_enc_report_t rep;
    CHECK(mw_enc_cfg_valid(&c) == MW_OK, "default config valid");
    CHECK(mw_encode_text("", &c, &x, &n, &rep) == MW_ERR_EMPTY, "empty text"); free(rep.notation);
    CHECK(mw_encode_text("   \n ", &c, &x, &n, NULL) == MW_ERR_EMPTY, "blank text");
    CHECK(mw_encode_text("###%%%", &c, &x, &n, NULL) == MW_ERR_EMPTY, "only unsupported");
    CHECK(mw_encode_text(NULL, &c, &x, &n, NULL) == MW_ERR_PARAM, "NULL text");

    mw_enc_cfg_t bad = c;
    bad.wpm = 2;        CHECK(mw_encode_text("A", &bad, &x, &n, NULL) == MW_ERR_PARAM, "wpm too low");
    bad = c; bad.wpm = 100;       CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "wpm too high");
    bad = c; bad.tone_hz = 50;    CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "tone too low");
    bad = c; bad.tone_hz = 9000;  CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "tone too high");
    bad = c; bad.volume = 0;      CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "volume 0");
    bad = c; bad.volume = 1.5;    CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "volume 1.5");
    bad = c; bad.rate = 100;      CHECK(mw_enc_cfg_valid(&bad) == MW_ERR_PARAM, "rate");

    char *long_text = malloc(20001);
    for (int i = 0; i < 20000; i += 2) { long_text[i] = 'E'; long_text[i + 1] = ' '; }
    long_text[20000] = 0;
    CHECK(mw_encode_text(long_text, &c, &x, &n, NULL) == MW_ERR_TOO_LARGE, "message over 20 minutes");
    free(long_text);
}

static void test_files(void)
{
    /* WAV round trip */
    mw_enc_cfg_t c;
    mw_enc_cfg_default(&c);
    int16_t *x; size_t n;
    mw_encode_text("SOS", &c, &x, &n, NULL);
    CHECK(mw_wav_write("test_tmp.wav", x, n, c.rate) == MW_OK, "write wav");
    int16_t *y; size_t m; uint32_t r;
    CHECK(mw_wav_read("test_tmp.wav", &y, &m, &r) == MW_OK, "read wav");
    CHECK(m == n && r == c.rate && memcmp(x, y, n * sizeof *x) == 0, "wav round trip identical");
    free(x); free(y);

    FILE *f = fopen("test_tmp.wav", "rb");                    /* standard 44-byte header */
    unsigned char h[44];
    CHECK(f && fread(h, 1, 44, f) == 44, "header");
    if (f) fclose(f);
    CHECK(!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVEfmt ", 8) && h[20] == 1 && h[22] == 1 && h[34] == 16, "WAV header fields");
    CHECK(mw_wav_read("does_not_exist.wav", &y, &m, &r) == MW_ERR_IO, "missing wav");
    f = fopen("test_tmp.bin", "wb"); fputs("not a wav file at all, just text", f); fclose(f);
    CHECK(mw_wav_read("test_tmp.bin", &y, &m, &r) == MW_ERR_FORMAT, "text file is not a wav");

    /* stereo WAV is mixed to mono */
    unsigned char st[44 + 8] = { 0 };
    memcpy(st, "RIFF", 4); st[4] = 36 + 8; memcpy(st + 8, "WAVEfmt ", 8); st[16] = 16; st[20] = 1; st[22] = 2;
    st[24] = 0x44; st[25] = 0xAC; st[28] = 0x10; st[29] = 0xB1; st[30] = 2; st[32] = 4; st[34] = 16;
    memcpy(st + 36, "data", 4); st[40] = 8;
    int16_t pairs[4] = { 1000, 3000, -2000, -4000 };
    memcpy(st + 44, pairs, 8);
    f = fopen("test_tmp.bin", "wb"); fwrite(st, 1, sizeof st, f); fclose(f);
    CHECK(mw_wav_read("test_tmp.bin", &y, &m, &r) == MW_OK && m == 2 && y[0] == 2000 && y[1] == -3000, "stereo -> mono");
    free(y);
    remove("test_tmp.wav"); remove("test_tmp.bin");

    /* text files: BOM removed, missing file, size limit */
    f = fopen("test_tmp.txt", "wb"); fputs("\xEF\xBB\xBFHELLO\nWORLD", f); fclose(f);
    char *t = NULL;
    CHECK(mw_load_text_file("test_tmp.txt", &t) == MW_OK && t && !strcmp(t, "HELLO\nWORLD"), "text file with BOM -> '%s'", t ? t : "(null)");
    free(t);
    CHECK(mw_load_text_file("no_such_file.txt", &t) == MW_ERR_IO && !t, "missing text file");
    f = fopen("test_tmp.txt", "wb");
    for (int i = 0; i < 1100; i++) { char blk[1024]; memset(blk, 'A', sizeof blk); fwrite(blk, 1, sizeof blk, f); }
    fclose(f);
    CHECK(mw_load_text_file("test_tmp.txt", &t) == MW_ERR_TOO_LARGE, "text file over 1 MB");
    remove("test_tmp.txt");
}

int main(void)
{
    TEST_BEGIN("encoder");
    test_timing();
    test_rates_and_report();
    test_errors();
    test_files();
    TEST_END();
}
