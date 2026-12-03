/* test_keying.c -- the live spacebar path: gliding gate, key timing, and a simulated
 * human operator keying at an uneven speed. */
#include "channel.h"
#include "keyboard.h"

static void test_gate_is_click_free(void)
{
    const uint32_t rate = 44100;
    mw_tonegen_t g;
    mw_tonegen_init(&g, rate, 800, 0.6);
    static int16_t b[44100];
    mw_tonegen_set_key(&g, 0);
    mw_tonegen_render(&g, b, 2000);
    int silent = 1;
    for (int i = 0; i < 2000; i++) if (b[i]) silent = 0;
    CHECK(silent, "key up = silence");

    mw_tonegen_set_key(&g, 1);
    mw_tonegen_render(&g, b, 8000);
    int peak_first_ms = 0, peak_late = 0;
    for (int i = 0; i < 44; i++) if (abs(b[i]) > peak_first_ms) peak_first_ms = abs(b[i]);
    for (int i = 4000; i < 8000; i++) if (abs(b[i]) > peak_late) peak_late = abs(b[i]);
    CHECK(peak_first_ms < peak_late / 4, "tone glides in (first ms peak %d, full %d)", peak_first_ms, peak_late);
    CHECK(abs(peak_late - (int)lrint(32767 * 0.6)) < 80, "full level %d", peak_late);

    /* the largest sample-to-sample jump while keying down and up is no larger than in the pure tone */
    mw_tonegen_set_key(&g, 0);
    mw_tonegen_render(&g, b + 8000, 8000);
    int max_jump = 0;
    for (int i = 1; i < 16000; i++) { int j = abs(b[i] - b[i - 1]); if (j > max_jump) max_jump = j; }
    int pure_jump = (int)lrint(2 * M_PI * 800 / rate * 32767 * 0.6) + 2;
    CHECK(max_jump <= pure_jump + pure_jump / 20, "no clicks: max jump %d, pure tone %d", max_jump, pure_jump);
    int tail = 0;
    for (int i = 8000 + 400; i < 16000; i++) if (b[i]) tail = 1;
    CHECK(!tail, "silent after the release ramp");
}

static void test_keyboard_toggle(void)
{
#ifndef _WIN32
    mw_keyboard_init();
    CHECK(!mw_keyboard_has_keyup(), "no key-up on this platform");
    CHECK(mw_space_state(-1) == 0, "starts up");
    CHECK(mw_space_state(' ') == 1, "first space starts the beep");
    CHECK(mw_space_state('x') == 1 && mw_space_state(-1) == 1, "other keys do nothing");
    CHECK(mw_space_state(' ') == 0, "second space stops it");
    mw_keyboard_done();
#endif
}

/* A person keying with uneven timing; the receiver must read it. */
static void human_case(const char *text, double wpm, double sigma, double drift, int trials,
                       int max_errors_each, int expect_exact_each)
{
    char *want = expected_text(text);
    size_t worst = 0, total = 0;
    int exact = 0;
    for (int t = 0; t < trials; t++) {
        static key_ev_t ev[4000];
        int n = human_keying(text, wpm, sigma, drift, ev, 4000);
        size_t m;
        int16_t *x = render_key(ev, n, 44100, 800, 0.6, 1.0, 1.5, &m);
        ch_noise(x, m, 150);
        char *got = decode_default(x, m, 44100, 800, 5);
        size_t d = got ? edit_distance(got, want) : 999;
        if (d > worst) worst = d;
        total += d;
        exact += d == 0;
        free(got); free(x);
    }
    printf("    %2.0f WPM, timing spread %2.0f%%, speed drift %2.0f%% : %d/%d exact, worst %zu errors, average %.1f\n",
           wpm, sigma * 100, drift * 100, exact, trials, worst, (double)total / trials);
    CHECK((int)worst <= max_errors_each, "%.0f WPM sigma %.2f: worst %zu errors (limit %d)", wpm, sigma, worst, max_errors_each);
    if (expect_exact_each) CHECK(exact == trials, "%.0f WPM sigma %.2f: only %d/%d exact", wpm, sigma, exact, trials);
    free(want);
}

static void test_human(void)
{
    const char *t = "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG";
    printf("  simulated hand keying through the live-key tone path (40 chars, noise rms 150):\n");
    human_case(t, 12, 0.00, 0.00, 1, 0, 1);       /* a perfect key                           */
    human_case(t, 12, 0.06, 0.05, 20, 1, 0);      /* a steady hand                           */
    human_case(t, 12, 0.12, 0.10, 20, 4, 0);      /* typical                                 */
    human_case(t, 18, 0.12, 0.10, 20, 4, 0);
    human_case(t, 8,  0.12, 0.10, 20, 4, 0);
    human_case(t, 12, 0.20, 0.15, 20, 14, 0);     /* sloppy                                  */
    printf("  (a perfectly regular key must be exact; spread/drift cases are bounded, not exact)\n");
}

int main(void)
{
    TEST_BEGIN("live keying");
    test_gate_is_click_free();
    test_keyboard_toggle();
    test_human();
    TEST_END();
}
