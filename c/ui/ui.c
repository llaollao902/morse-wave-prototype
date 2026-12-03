/* ui.c -- helpers and the main menu of the interactive program. */
#define _XOPEN_SOURCE 700
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#  include <stdlib.h>
#else
#  include <limits.h>
#  include <unistd.h>
#endif

void ui_clear(void) { term_invalidate(); }

void ui_line(int row, const char *fmt, ...)
{
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    term_put_line(row, buf);
}

void ui_header(const char *subtitle)
{
    enum { INNER = 54 };
    char top[256] = "", bot[256] = "", mid[160];
    size_t t = 0, b = 0;
    t += (size_t)snprintf(top + t, sizeof top - t, C_CYAN "  \xE2\x95\xAD");
    b += (size_t)snprintf(bot + b, sizeof bot - b, C_CYAN "  \xE2\x95\xB0");
    for (int i = 0; i < INNER; i++) {
        t += (size_t)snprintf(top + t, sizeof top - t, "\xE2\x94\x80");
        b += (size_t)snprintf(bot + b, sizeof bot - b, "\xE2\x94\x80");
    }
    snprintf(top + t, sizeof top - t, "\xE2\x95\xAE" C_RESET);
    snprintf(bot + b, sizeof bot - b, "\xE2\x95\xAF" C_RESET);
    snprintf(mid, sizeof mid, "   MORSEWAVE   Morse code over sound   v%s", MW_VERSION_STRING);
    ui_line(1, "");
    ui_line(2, "%s", top);
    ui_line(3, C_CYAN "  \xE2\x94\x82" C_RESET C_BOLD "%-*s" C_RESET C_CYAN "\xE2\x94\x82" C_RESET, INNER, mid);
    ui_line(4, "%s", bot);
    ui_line(5, "");
    ui_line(6, C_BOLD "  %s" C_RESET, subtitle);
}

void ui_footer(const char *hints)
{
    int cols, rows;
    term_get_size(&cols, &rows);
    if (rows > MW_MAX_SCREEN_ROWS) rows = MW_MAX_SCREEN_ROWS;
    ui_line(rows, C_DIM "  %s" C_RESET, hints);
}

int ui_wait_key(void)
{
    for (;;) {
        int k = term_poll_key();
        if (k >= 0) return k;
        mw_sleep_ms(15);
    }
}

static void strip_quotes(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
    char *p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    if (n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1] == s[0]) { memmove(s, s + 1, n - 2); s[n - 2] = '\0'; }
}

int ui_prompt(int row, const char *prompt, char *buf, size_t cap)
{
    int ok = term_read_line(row, prompt, buf, cap);
    strip_quotes(buf);
    return ok;
}

int ui_yes_no(int row, const char *question, int default_yes)
{
    ui_line(row, "%s %s", question, default_yes ? "[Y/n]" : "[y/N]");
    term_flush();
    for (;;) {
        int k = ui_wait_key();
        if (k == 'y' || k == 'Y') return 1;
        if (k == 'n' || k == 'N') return 0;
        if (k == '\r' || k == '\n') return default_yes;
    }
}

void ui_message(const char *title, const char *fmt, ...)
{
    char text[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    ui_clear();
    ui_header(title);
    char lines[12][128];
    int n = 0;
    ui_wrap(text, 70, lines, 12, &n);
    for (int i = 0; i < n; i++) ui_line(8 + i, "  %s", lines[i]);
    ui_line(9 + n, C_DIM "  Press any key to continue." C_RESET);
    term_flush();
    ui_wait_key();
}

/* Word-wraps `text` (which may contain newlines) to `width` columns. */
void ui_wrap(const char *text, int width, char lines[][128], int max_lines, int *count)
{
    int n = 0, len = 0;
    char cur[128] = "";
    if (width > 120) width = 120;
    for (const char *p = text; ; p++) {
        char c = *p;
        if (c == '\n' || c == '\0') {
            if (n < max_lines) { memcpy(lines[n], cur, (size_t)len); lines[n][len] = '\0'; n++; }
            len = 0; cur[0] = '\0';
            if (c == '\0') break;
            continue;
        }
        if (len >= width) {                       /* wrap at the last space if there is one */
            int cut = len;
            while (cut > 0 && cur[cut - 1] != ' ') cut--;
            if (cut == 0) cut = len;
            if (n < max_lines) { memcpy(lines[n], cur, (size_t)cut); lines[n][cut] = '\0'; n++; }
            int rest = len - cut;
            memmove(cur, cur + cut, (size_t)rest);
            len = rest;
            while (len && cur[0] == ' ') { memmove(cur, cur + 1, (size_t)--len); }
        }
        if (len == 0 && c == ' ') continue;
        cur[len++] = c;
    }
    *count = n;
}

void ui_timestamp_name(const char *prefix, const char *ext, char *out, size_t cap)
{
    time_t now = time(NULL);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", localtime(&now));
    snprintf(out, cap, "%s_%s.%s", prefix, stamp, ext);
}

void ui_abs_path(const char *path, char *out, size_t cap)
{
#ifdef _WIN32
    char full[1024];
    if (_fullpath(full, path, sizeof full)) { snprintf(out, cap, "%s", full); return; }
#else
    char full[PATH_MAX];
    if (realpath(path, full)) { snprintf(out, cap, "%s", full); return; }
#endif
    snprintf(out, cap, "%s", path);
}

/* ---- main menu ---------------------------------------------------------------- */

static void draw_main(void)
{
    ui_header("Main menu");
    ui_line(8,  "   " C_BOLD C_GREEN "[1]" C_RESET "  " C_BOLD "Encoder" C_RESET "    text  \xE2\x86\x92  Morse beeps");
    ui_line(9,  "        " C_DIM "from a text file, typed text (saves a .wav), or live spacebar keying" C_RESET);
    ui_line(11, "   " C_BOLD C_GREEN "[2]" C_RESET "  " C_BOLD "Decoder" C_RESET "    Morse beeps  \xE2\x86\x92  text");
    ui_line(12, "        " C_DIM "listens through the microphone, or reads a .wav file" C_RESET);
    ui_line(14, "   " C_BOLD C_GREEN "[3]" C_RESET "  " C_BOLD "Settings" C_RESET "   speed, pitch, volume, sensitivity, audio devices");
    ui_line(15, "   " C_BOLD C_GREEN "[4]" C_RESET "  " C_BOLD "Morse chart" C_RESET "   every character with its pattern, binary and hex code");
    ui_line(16, "   " C_BOLD C_GREEN "[5]" C_RESET "  Exit");

    char dev[160];
    ui_line(18, C_DIM "   Speed %.1f WPM  \xC2\xB7  Pitch %.0f Hz  \xC2\xB7  Volume %.0f%%  \xC2\xB7  Sensitivity %d" C_RESET,
            g_set.wpm, g_set.tone_hz, g_set.volume * 100.0, g_set.sensitivity);
    if (mw_audio_available()) {
        snprintf(dev, sizeof dev, "%s", mw_audio_device_name(g_set.out_device, 1));
        ui_line(19, C_DIM "   Speaker:    %.70s" C_RESET, dev);
        snprintf(dev, sizeof dev, "%s", mw_audio_device_name(g_set.in_device, 0));
        ui_line(20, C_DIM "   Microphone: %.70s" C_RESET, dev);
    } else {
        ui_line(19, C_YELLOW "   Live audio is NOT available in this build (no PortAudio): only .wav files work." C_RESET);
        ui_line(20, "");
    }
    ui_footer("Press 1, 2, 3, 4 or 5");
    term_flush();
}

void ui_main(void)
{
    char err[200];
    mw_audio_init(err, sizeof err);              /* quietly; screens report problems themselves */
    for (;;) {
        ui_clear();
        draw_main();
        int k = ui_wait_key();
        if (k == '1' || k == 'e' || k == 'E') ui_encoder();
        else if (k == '2' || k == 'd' || k == 'D') ui_decoder();
        else if (k == '3' || k == 's' || k == 'S') ui_settings();
        else if (k == '4' || k == 'c' || k == 'C') ui_chart();
        else if (k == '5' || k == 'q' || k == 'Q' || k == 'x' || k == 'X') break;
    }
    mw_audio_terminate();
}
