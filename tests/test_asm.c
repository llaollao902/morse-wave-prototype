/* test_asm.c -- every assembly routine against a plain C reference. */
#include "test_util.h"
#include "asm_interface.h"
#include <ctype.h>

static int16_t g_lut[MW_SINE_LUT_SIZE];


static void test_synth(void)
{
    for (int i = 0; i < MW_SINE_LUT_SIZE; i++) g_lut[i] = (int16_t)lrint(32767.0 * sin(2 * M_PI * i / MW_SINE_LUT_SIZE));
    const double fs = 44100, hz = 800;
    mw_osc_t o = { 0, (uint32_t)llround(hz * 4294967296.0 / fs), 20000, 0, g_lut };
    enum { N = 4410 };
    static int16_t out[N], ref[N];
    CHECK(mw_synth_tone(out, N, &o) == N, "synth returns n");
    /* C reference of the same integer algorithm */
    uint32_t ph = 0, inc = o.phase_inc;
    for (int i = 0; i < N; i++) { ref[i] = (int16_t)(((int32_t)g_lut[ph >> 20] * 20000) >> 15); ph += inc; }
    int bad = 0;
    for (int i = 0; i < N; i++) bad += out[i] != ref[i];
    CHECK(bad == 0, "synth differs from reference in %d samples", bad);
    CHECK(o.phase == ph, "phase state persisted");

    /* the tone really is at 800 Hz with the right amplitude: Goertzel at 800 and at 1000 */
    double c800 = 2 * cos(2 * M_PI * 800 / fs), c1000 = 2 * cos(2 * M_PI * 1000 / fs), p800, p1000;
    mw_goertzel_power(out, N, &c800, &p800);
    mw_goertzel_power(out, N, &c1000, &p1000);
    double amp = 2 * sqrt(p800) / N;
    CHECK(fabs(amp - 20000) < 200, "measured amplitude %.0f", amp);
    CHECK(p1000 < p800 * 1e-3, "no energy at 1000 Hz");

    /* continuity across two calls */
    mw_osc_t o2 = { 0, inc, 20000, 0, g_lut };
    static int16_t two[N];
    mw_synth_tone(two, 1000, &o2);
    mw_synth_tone(two + 1000, N - 1000, &o2);
    bad = 0;
    for (int i = 0; i < N; i++) bad += two[i] != out[i];
    CHECK(bad == 0, "split synthesis equals one-shot (%d diffs)", bad);
    CHECK(mw_synth_tone(out, 0, &o2) == 0, "n = 0");
}

static void test_fade(void)
{
    static int16_t b[1000];
    for (int i = 0; i < 1000; i++) b[i] = 10000;
    mw_apply_fade(b, 1000, 100);
    CHECK(b[0] == 0 && b[999] == 0, "ends are silent (%d, %d)", b[0], b[999]);
    CHECK(b[100] == 10000 && b[500] == 10000 && b[899] == 10000, "middle untouched");
    int mono = 1;
    for (int i = 1; i < 100; i++) mono &= b[i] >= b[i - 1];
    for (int i = 901; i < 1000; i++) mono &= b[i] <= b[i - 1];
    CHECK(mono, "ramps are monotonic");
    CHECK(b[50] > 4500 && b[50] < 5500, "mid-ramp about half (%d)", b[50]);
    int16_t s[10]; for (int i = 0; i < 10; i++) s[i] = 1000;
    mw_apply_fade(s, 10, 100);                       /* ramp longer than half: shortened */
    CHECK(s[0] == 0 && s[9] == 0, "short buffer fades without overrun");
    mw_apply_fade(s, 0, 5);
    mw_apply_fade(s, 10, 0);
    CHECK(1, "n=0 and ramp=0 are safe");
}

static void test_goertzel_and_stats(void)
{
    const double fs = 44100;
    enum { N = 220 };
    int16_t x[N];
    for (double hz = 400; hz <= 2400; hz += 400) {
        for (int i = 0; i < N; i++) x[i] = (int16_t)lrint(12000 * sin(2 * M_PI * hz * i / fs + 0.7));
        double c = 2 * cos(2 * M_PI * hz / fs), p;
        mw_goertzel_power(x, N, &c, &p);
        /* reference single-bin DFT */
        double re = 0, im = 0;
        for (int i = 0; i < N; i++) { re += x[i] * cos(2 * M_PI * hz * i / fs); im -= x[i] * sin(2 * M_PI * hz * i / fs); }
        double ref = re * re + im * im;
        CHECK(fabs(p - ref) / ref < 1e-6, "goertzel %.0f Hz: %g vs %g", hz, p, ref);
    }
    double c = 2 * cos(2 * M_PI * 800 / fs), p = 1;
    CHECK(mw_goertzel_power(x, 0, &c, &p) == 0 && p == 0, "n = 0 gives power 0");

    int16_t y[7] = { 100, -300, 32767, -32768, 5, 0, -1 };
    uint64_t st[2];
    CHECK(mw_signal_stats(y, 7, st) == 7, "stats returns n");
    uint64_t sum = 0; int peak = 0;
    for (int i = 0; i < 7; i++) { sum += (uint64_t)((int64_t)y[i] * y[i]); if (abs(y[i]) > peak) peak = abs(y[i]); }
    CHECK(st[0] == sum, "sum of squares %llu vs %llu", (unsigned long long)st[0], (unsigned long long)sum);
    CHECK(st[1] == (uint64_t)peak && peak == 32768, "peak %llu", (unsigned long long)st[1]);
    mw_signal_stats(y, 0, st);
    CHECK(st[0] == 0 && st[1] == 0, "stats of nothing");
}

static void test_pack(void)
{
    CHECK(mw_pack_pattern(".", 1) == 2, ". -> 2");
    CHECK(mw_pack_pattern("-", 1) == 3, "- -> 3");
    CHECK(mw_pack_pattern(".-", 2) == 5, ".- -> 5");
    CHECK(mw_pack_pattern("-.", 2) == 6, "-. -> 6");
    CHECK(mw_pack_pattern("........", 8) == 256, "8 dots -> 256");
    CHECK(mw_pack_pattern("--------", 8) == 511, "8 dashes -> 511");
    CHECK(mw_pack_pattern("", 0) == 0 && mw_pack_pattern("........-", 9) == 0 && mw_pack_pattern(".x", 2) == 0, "invalid -> 0");
    /* all patterns up to 8 symbols give different codes */
    static unsigned char seen[512];
    int dup = 0;
    for (int len = 1; len <= 8; len++)
        for (int v = 0; v < (1 << len); v++) {
            char s[9];
            for (int k = 0; k < len; k++) s[k] = (v >> (len - 1 - k)) & 1 ? '-' : '.';
            uint32_t code = mw_pack_pattern(s, (size_t)len);
            if (code < 2 || code > 511 || seen[code]++) dup++;
        }
    CHECK(dup == 0, "%d duplicate or out-of-range codes", dup);
}

/* ---------------- C references ---------------- */
static const char *REF[][2] = {
 {"A",".-"},{"B","-..."},{"C","-.-."},{"D","-.."},{"E","."},{"F","..-."},{"G","--."},{"H","...."},{"I",".."},
 {"J",".---"},{"K","-.-"},{"L",".-.."},{"M","--"},{"N","-."},{"O","---"},{"P",".--."},{"Q","--.-"},{"R",".-."},
 {"S","..."},{"T","-"},{"U","..-"},{"V","...-"},{"W",".--"},{"X","-..-"},{"Y","-.--"},{"Z","--.."},
 {"0","-----"},{"1",".----"},{"2","..---"},{"3","...--"},{"4","....-"},{"5","....."},{"6","-...."},{"7","--..."},
 {"8","---.."},{"9","----."},{".",".-.-.-"},{",","--..--"},{"?","..--.."},{"'",".----."},{"!","-.-.--"},
 {"/","-..-."},{"(","-.--."},{")","-.--.-"},{"&",".-..."},{":","---..."},{";","-.-.-."},{"=","-...-"},
 {"+",".-.-."},{"-","-....-"},{"_","..--.-"},{"\"",".-..-."},{"$","...-..-"},{"@",".--.-."}};
#define NREF ((int)(sizeof REF / sizeof REF[0]))

static const char *ref_pattern(int ch)
{
    ch = toupper(ch);
    for (int i = 0; i < NREF; i++) if (REF[i][0][0] == ch) return REF[i][1];
    return NULL;
}

static size_t ref_encode(const char *t, char *out, size_t cap, size_t *skipped)
{
    size_t o = 0, sk = 0; int have = 0, word = 0;
    if (!cap) return 0;
    for (; *t; t++) {
        if (*t == ' ' || *t == '\t' || *t == '\n' || *t == '\r') { if (have) word = 1; continue; }
        const char *p = ref_pattern((unsigned char)*t);
        if (!p) { sk++; continue; }
        size_t need = strlen(p) + (have ? (word ? 3 : 1) : 0);
        if (o + need + 1 > cap) break;
        if (have) { if (word) { out[o++] = ' '; out[o++] = '/'; out[o++] = ' '; } else out[o++] = ' '; }
        memcpy(out + o, p, strlen(p)); o += strlen(p);
        have = 1; word = 0;
    }
    out[o] = 0; if (skipped) *skipped = sk;
    return o;
}

/* ---------------- table ---------------- */
static void test_table(void)
{
    CHECK(mw_morse_init() == NREF && mw_morse_count() == NREF, "table has %d entries (got %d)", NREF, mw_morse_count());
    CHECK(mw_morse_record(NREF) == NULL && mw_morse_record(1000) == NULL, "record out of range is NULL");
    int bad = 0;
    for (int i = 0; i < NREF; i++) {
        const char *r = mw_morse_record((size_t)i);
        bad += !r || r[0] != REF[i][0][0] || strcmp(r + 1, REF[i][1]) != 0;
    }
    CHECK(bad == 0, "%d table records differ from the reference", bad);
    bad = 0;
    for (int c = -2; c < 300; c++) {
        const char *a = mw_morse_pattern(c), *b = (c >= 0 && c < 256) ? ref_pattern(c) : NULL;
        if (c >= 256 || c < 0) b = NULL;
        if ((a == NULL) != (b == NULL) || (a && strcmp(a, b))) bad++;
    }
    CHECK(bad == 0, "%d pattern lookups differ", bad);
    for (int i = 0; i < NREF; i++) {
        const char *p = REF[i][1];
        CHECK(mw_morse_char(p, strlen(p)) == REF[i][0][0], "char for %s", p);
    }
}

/* ---------------- pack / unpack / recursion ---------------- */
static void test_pack_unpack(void)
{
    int bad = 0, badr = 0;
    for (int len = 0; len <= 10; len++)
        for (int v = 0; v < (1 << len); v++) {
            char s[12] = "";
            for (int k = 0; k < len; k++) s[k] = (v >> (len - 1 - k)) & 1 ? '-' : '.';
            uint32_t a = mw_pack_pattern(s, (size_t)len), b = mw_pack_pattern_rec(s, (size_t)len);
            bad += a != b;
            uint32_t want = 0;
            if (len >= 1 && len <= 8) want = (1u << len) | (uint32_t)v;
            badr += a != want;
        }
    CHECK(bad == 0, "iterative and recursive packers differ %d times", bad);
    CHECK(badr == 0, "packed value differs from formula %d times", badr);
    CHECK(mw_pack_pattern_rec(".x.", 3) == 0 && mw_pack_pattern_rec("x", 1) == 0, "recursive packer rejects bad symbols");

    int ub = 0;
    for (uint32_t code = 2; code < 512; code++) {
        char out[16];
        size_t n = mw_unpack_pattern(code, out);
        int hb = 31 - __builtin_clz(code);
        if ((int)n != hb || out[n] != 0 || mw_pack_pattern(out, n) != code) ub++;
    }
    CHECK(ub == 0, "unpack/pack round trip fails for %d codes", ub);
    char o[16] = "zz";
    CHECK(mw_unpack_pattern(0, o) == 0 && mw_unpack_pattern(1, o) == 0 && mw_unpack_pattern(512, o) == 0, "unpack rejects 0, 1, >511");
}

static void test_format(void)
{
    char b[40], h[16];
    CHECK(mw_format_binary(5, 9, b) == 9 && !strcmp(b, "000000101"), "binary 5 -> %s", b);
    CHECK(mw_format_binary(0xA5, 8, b) == 8 && !strcmp(b, "10100101"), "binary A5 -> %s", b);
    CHECK(mw_format_binary(0xFFFFFFFFu, 32, b) == 32 && strlen(b) == 32 && b[0] == '1' && b[31] == '1', "binary 32 bits");
    CHECK(mw_format_binary(3, 0, b) == 0 && b[0] == 0, "binary 0 digits");
    CHECK(mw_format_hex(0x1AF, 3, h) == 3 && !strcmp(h, "1AF"), "hex 1AF -> %s", h);
    CHECK(mw_format_hex(0xBEEF, 8, h) == 8 && !strcmp(h, "0000BEEF"), "hex padded -> %s", h);
    CHECK(mw_format_hex(0x12345, 2, h) == 2 && !strcmp(h, "45"), "hex truncates to low digits -> %s", h);
    int bad = 0;
    for (int i = 0; i < 2000; i++) {
        uint32_t v = rnd32(); size_t n = 1 + rnd32() % 32;
        mw_format_binary(v, n, b);
        for (size_t k = 0; k < n; k++) bad += b[k] != (((v >> (n - 1 - k)) & 1) ? '1' : '0');
        char ref[16]; snprintf(ref, sizeof ref, "%08X", v);
        mw_format_hex(v, 8, h); bad += strcmp(h, ref) != 0;
    }
    CHECK(bad == 0, "random binary/hex formatting: %d wrong", bad);
}

/* ---------------- text / timeline ---------------- */
static void test_text(void)
{
    char a[400], b[400]; size_t sa, sb;
    static const char *fixed[] = {"SOS", "SOS HI", "  hello   world  ", "A#B%C", "", "   ", "a\tb\nc\r\nd", "(x+y)=$5 & @me!",
                                  "100% sure", "~~~", "A  \n  B", "x"};
    for (size_t i = 0; i < sizeof fixed / sizeof *fixed; i++) {
        size_t na = mw_morse_encode_asm(fixed[i], a, sizeof a, &sa), nb = ref_encode(fixed[i], b, sizeof b, &sb);
        CHECK(na == nb && !strcmp(a, b) && sa == sb, "encode \"%s\": asm \"%s\" vs ref \"%s\"", fixed[i], a, b);
    }
    CHECK(mw_morse_encode_asm("SOS HI", a, sizeof a, NULL) == 21 && !strcmp(a, "... --- ... / .... .."), "SOS HI");
    int bad = 0;
    for (int i = 0; i < 3000; i++) {
        char t[80]; size_t n = rnd32() % 70;
        for (size_t k = 0; k < n; k++) { uint32_t r = rnd32(); t[k] = (char)(r % 9 == 0 ? ' ' : r % 31 == 0 ? '\n' : 32 + (r >> 8) % 95); }
        t[n] = 0;
        size_t cap = 1 + rnd32() % 120;
        char x[130], y[130]; memset(x, 0x55, sizeof x); memset(y, 0x55, sizeof y);
        size_t na = mw_morse_encode_asm(t, x, cap, &sa), nb = ref_encode(t, y, cap, &sb);
        bad += na != nb || sa != sb || memcmp(x, y, cap + 1) != 0;       /* also: nothing written beyond cap (guard byte) */
    }
    CHECK(bad == 0, "random encode vs reference (including tiny buffers): %d differ", bad);
    char g[4] = {0x55, 0x55, 0x55, 0x55};
    CHECK(mw_morse_encode_asm("SOS", g, 0, NULL) == 0 && g[0] == 0x55, "cap 0 writes nothing");
}

static void test_timeline(void)
{
    mw_run_t runs[64]; size_t beeps = 99;
    size_t n = mw_notation_to_runs("... --- ...", runs, &beeps);
    /* 9 beeps and 8 silences = 17 records */
    CHECK(n == 17 && beeps == 9, "SOS runs %zu beeps %zu", n, beeps);
    CHECK(runs[0].tone == 1 && runs[0].units == 1 && runs[1].tone == 0 && runs[1].units == 1, "dot, 1-unit gap");
    CHECK(runs[5].tone == 0 && runs[5].units == 3 && runs[6].tone == 1 && runs[6].units == 3, "letter gap 3, dash 3 (got %u,%u)", runs[5].units, runs[6].units);
    n = mw_notation_to_runs(".- / -.", runs, &beeps);
    CHECK(n == 7 && beeps == 4 && runs[3].units == 7 && runs[3].tone == 0, "word gap 7 (n=%zu)", n);
    CHECK(mw_runs_total_units(runs, n) == 1+1+3+7+3+1+1, "total units %zu", mw_runs_total_units(runs, n));
    CHECK(mw_notation_to_runs("", runs, &beeps) == 0 && beeps == 0, "empty");
    CHECK(mw_notation_to_runs("  / /  ", runs, &beeps) == 0 && beeps == 0, "only separators");
    CHECK(mw_notation_to_runs(" .  ", runs, NULL) == 1 && runs[0].tone == 1, "leading/trailing separators, NULL beeps");
    CHECK(mw_notation_to_runs(".-x.", runs, &beeps) == 5 && beeps == 3, "unknown char ignored");
    /* random against a C reference */
    int bad = 0;
    for (int i = 0; i < 2000; i++) {
        char s[60]; size_t len = rnd32() % 50;
        for (size_t k = 0; k < len; k++) s[k] = ".- /"[rnd32() % 4];
        s[len] = 0;
        mw_run_t ra[128], rb[128]; size_t ba = 0, bb = 0, kb = 0, gap = 1; int have = 0;
        for (const char *p = s; *p; p++) {
            if (*p == '.' || *p == '-') {
                if (have) { rb[kb].tone = 0; rb[kb++].units = (uint32_t)gap; }
                rb[kb].tone = 1; rb[kb++].units = *p == '.' ? 1 : 3; have = 1; bb++; gap = 1;
            } else if (*p == ' ') { if (gap < 3) gap = 3; }
            else gap = 7;
        }
        size_t ka = mw_notation_to_runs(s, ra, &ba);
        bad += ka != kb || ba != bb || memcmp(ra, rb, kb * sizeof *ra) != 0;
    }
    CHECK(bad == 0, "random notation_to_runs: %d differ", bad);
}

/* ---------------- WAV header / endianness ---------------- */
static void test_endian(void)
{
    uint8_t h[44];
    CHECK(mw_wav_header(h, 1000, 44100) == 44, "header size");
    static const uint8_t want[44] = {'R','I','F','F', 0xD0,0x07,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
        0x44,0xAC,0,0, 0x88,0x58,1,0, 2,0, 16,0, 'd','a','t','a', 0xD0,0x07,0,0};
    uint8_t w2[44]; memcpy(w2, want, 44);
    w2[4] = 0xF4;                                     /* RIFF size = 36 + 2000 = 2036 = 0x07F4 */
    CHECK(memcmp(h, w2, 44) == 0, "WAV header bytes differ");
    mw_wav_header(h, 0xFFFFFFFFu / 2, 8000);
    CHECK(mw_load_le32(h + 24) == 8000 && mw_load_le32(h + 40) == (0xFFFFFFFFu / 2) * 2, "large sizes");
    const uint8_t b[4] = {0x11, 0x22, 0x33, 0x44};
    CHECK(mw_load_le16(b) == 0x2211, "le16");
    CHECK(mw_load_le32(b) == 0x44332211u, "le32");
    CHECK(mw_load_be32(b) == 0x11223344u, "be32");
    CHECK(mw_bswap32(0x11223344u) == 0x44332211u && mw_bswap32(mw_bswap32(0xDEADBEEFu)) == 0xDEADBEEFu, "bswap32");
    uint8_t o[4]; mw_store_be32(o, 0xA1B2C3D4u);
    CHECK(o[0] == 0xA1 && o[1] == 0xB2 && o[2] == 0xC3 && o[3] == 0xD4, "store_be32");
    uint32_t one = 1;
    CHECK(mw_endian_probe() == 4 && *(uint8_t *)&one == 1, "this machine is little endian (probe %u)", mw_endian_probe());
}

/* ---------------- bit operations ---------------- */
static void test_bits(void)
{
    CHECK(mw_bits_push(0, 1) == 1 && mw_bits_push(1, 0) == 2 && mw_bits_push(3, 1) == 7, "push");
    CHECK(mw_bits_push(0x8000000000000000ull, 1) == 1, "push drops the oldest bit");
    CHECK(mw_bits_push(0, 3) == 1 && mw_bits_push(0, 2) == 0, "only bit 0 of the new value is used");
    CHECK(mw_bits_run_length(0) == 64 && mw_bits_run_length(~0ull) == 64, "all equal -> 64");
    CHECK(mw_bits_run_length(1) == 1 && mw_bits_run_length(2) == 1 && mw_bits_run_length(6) == 1 && mw_bits_run_length(7) == 3
          && mw_bits_run_length(8) == 3 && mw_bits_run_length(24) == 3, "run length samples");
    CHECK(mw_bits_popcount(0) == 0 && mw_bits_popcount(~0ull) == 64 && mw_bits_popcount(0xF0F0) == 8 && mw_bits_popcount(1ull << 63) == 1, "popcount samples");
    int bad = 0;
    for (int i = 0; i < 20000; i++) {
        uint64_t v = ((uint64_t)rnd32() << 32) | rnd32();
        if (i % 3 == 0) v &= ((uint64_t)rnd32() << 32) | rnd32();         /* sparse */
        if (i % 5 == 0) { int sh = rnd32() % 64; v = (v >> sh) << sh; }  /* long runs of zeros at the bottom */
        if (i % 7 == 0) v |= (1ull << (rnd32() % 64)) - 1;                /* long runs of ones at the bottom  */
        unsigned pc = 0; for (int k = 0; k < 64; k++) pc += (v >> k) & 1;
        unsigned run = 1; while (run < 64 && ((v >> run) & 1) == (v & 1)) run++;
        bad += mw_bits_popcount(v) != pc || mw_bits_run_length(v) != run;
    }
    CHECK(bad == 0, "random bit routines vs reference: %d wrong", bad);
}

static void test_letters(void)
{
    uint32_t f[] = {1, 2, 3, 4, 5, 6, 7};
    char o[16];
    CHECK(mw_beeps_to_pattern(f, 7, 4, o) == 7 && !strcmp(o, "...----"), "dash at 4: %s", o);
    CHECK(mw_beeps_to_pattern(f, 0, 4, o) == 0 && o[0] == 0, "no beeps");
    CHECK(mw_beeps_to_pattern(f, 3, 0, o) == 3 && !strcmp(o, "---"), "dash_at 0: all dashes");
    CHECK(mw_beeps_to_pattern(f, 3, 0xFFFFFFFFu, o) == 3 && !strcmp(o, "..."), "dash_at max: all dots");
}

int main(void)
{
    TEST_BEGIN("assembly routines");
    mw_morse_init();
    test_synth();
    test_fade();
    test_goertzel_and_stats();
    test_pack();
    test_table();
    test_pack_unpack();
    test_format();
    test_text();
    test_timeline();
    test_endian();
    test_bits();
    test_letters();
    TEST_END();
}
