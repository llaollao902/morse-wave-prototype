/* test_asm.c -- every assembly routine against a plain C reference, plus the ABI contract. */
#include "test_util.h"
#include "asm_interface.h"
#include <math.h>

static int16_t g_lut[MW_SINE_LUT_SIZE];

static uint64_t call_probe(void *fn, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t *viol)
{
    abi_call_t c = { fn, a1, a2, a3, a4, 0, 0 };
    mw_abi_probe(&c);
    *viol = c.violated;
    return c.ret;
}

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

static void test_ramp(void)
{
    static int16_t b[400], r[400];
    for (int i = 0; i < 400; i++) b[i] = r[i] = (int16_t)(i % 2 ? -30000 : 32767);
    mw_ramp_t st = { 0, 65536, 655 };               /* rises 0 -> 1 in ~100 samples */
    CHECK(mw_ramp_gain(b, 400, &st) == 400, "returns n");
    /* reference */
    int32_t g = 0; int bad = 0;
    for (int i = 0; i < 400; i++) {
        if (g < 65536) { g += 655; if (g > 65536) g = 65536; }
        int16_t want = (int16_t)(((int64_t)r[i] * g) >> 16);
        bad += b[i] != want;
    }
    CHECK(bad == 0, "ramp up differs in %d samples", bad);
    CHECK(st.gain_q16 == 65536, "gain reached 1.0");
    CHECK(abs(b[399] - r[399]) <= 1 && abs(b[398] - r[398]) <= 1, "full gain leaves samples alone");

    /* glide down and hold at zero */
    st.target_q16 = 0;
    for (int i = 0; i < 400; i++) b[i] = 20000;
    mw_ramp_gain(b, 400, &st);
    CHECK(st.gain_q16 == 0, "gain reached 0");
    CHECK(b[0] < 20000 && b[399] == 0, "down ramp (%d ... %d)", b[0], b[399]);
    /* target between: never overshoots */
    st.gain_q16 = 0; st.target_q16 = 32768; st.step_q16 = 20000;
    mw_ramp_gain(b, 4, &st);
    CHECK(st.gain_q16 == 32768, "stops at the target");
    st.gain_q16 = 50000; st.target_q16 = 40000; st.step_q16 = 30000;
    mw_ramp_gain(b, 1, &st);
    CHECK(st.gain_q16 == 40000, "no undershoot");
    CHECK(mw_ramp_gain(b, 0, &st) == 0, "n=0");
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

static void test_abi(void)
{
    uint64_t v, r;
    static int16_t buf[300];
    uint64_t st[2];
    double coeff = 1.8, power = 0;
    mw_osc_t o = { 0, 123456789u, 10000, 0, g_lut };
    mw_ramp_t rp = { 0, 65536, 300 };
    for (int i = 0; i < 300; i++) buf[i] = (int16_t)(i * 50);

    r = call_probe((void *)mw_synth_tone, (uint64_t)(uintptr_t)buf, 300, (uint64_t)(uintptr_t)&o, 0, &v);
    CHECK(v == 0 && r == 300, "mw_synth_tone ABI (violations 0x%llx)", (unsigned long long)v);
    call_probe((void *)mw_apply_fade, (uint64_t)(uintptr_t)buf, 300, 20, 0, &v);
    CHECK(v == 0, "mw_apply_fade ABI (0x%llx)", (unsigned long long)v);
    r = call_probe((void *)mw_ramp_gain, (uint64_t)(uintptr_t)buf, 300, (uint64_t)(uintptr_t)&rp, 0, &v);
    CHECK(v == 0 && r == 300, "mw_ramp_gain ABI (0x%llx)", (unsigned long long)v);
    r = call_probe((void *)mw_goertzel_power, (uint64_t)(uintptr_t)buf, 300, (uint64_t)(uintptr_t)&coeff, (uint64_t)(uintptr_t)&power, &v);
    CHECK(v == 0 && r == 300, "mw_goertzel_power ABI (0x%llx)", (unsigned long long)v);
    r = call_probe((void *)mw_signal_stats, (uint64_t)(uintptr_t)buf, 300, (uint64_t)(uintptr_t)st, 0, &v);
    CHECK(v == 0 && r == 300, "mw_signal_stats ABI (0x%llx)", (unsigned long long)v);
    r = call_probe((void *)mw_pack_pattern, (uint64_t)(uintptr_t)"-.-.", 4, 0, 0, &v);
    CHECK(v == 0 && r == 0x1A, "mw_pack_pattern ABI (0x%llx) result %llu", (unsigned long long)v, (unsigned long long)r);
}

int main(void)
{
    TEST_BEGIN("assembly routines");
    test_synth();
    test_fade();
    test_ramp();
    test_goertzel_and_stats();
    test_pack();
    test_abi();
    TEST_END();
}
