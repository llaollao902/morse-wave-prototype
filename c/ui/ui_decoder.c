/* ui_decoder.c -- the Decoder screens: live microphone and WAV file. */
#define _POSIX_C_SOURCE 200809L
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "decoder.h"
#include <stdlib.h>
#include <string.h>

#define MAX_CAPTURE_SECONDS 300

/* Draws the decoded text, wrapped, from `first_row` to `last_row`; shows the end of long text. */
static void draw_text(const char *text, size_t len, int first_row, int last_row, int cols)
{
    enum { MAXL = 400 };
    static char lines[MAXL][128];
    int n = 0, width = cols - 6;
    if (width > 100) width = 100;
    if (width < 20) width = 20;
    /* only wrap the tail of very long texts */
    const char *start = text;
    if (len > 4000) start = text + len - 4000;
    ui_wrap(start, width, lines, MAXL, &n);
    int room = last_row - first_row + 1;
    if (room < 1) room = 1;
    int from = n > room ? n - room : 0;
    for (int r = 0; r < room; r++) {
        int i = from + r;
        if (i < n) ui_line(first_row + r, "    " C_BOLD "%s" C_RESET "%s", lines[i], (i == n - 1) ? C_GREEN "\xE2\x96\x8C" C_RESET : "");
        else ui_line(first_row + r, "");
    }
}

/* ---- live listening -------------------------------------------------------------- */

static void live_listen(void)
{
    char err[300];
    mw_dec_cfg_t dc;
    settings_dec_cfg(&dc);
    mw_decoder_t *d = mw_decoder_new(&dc);
    if (!d) { ui_message("Decoder", "Invalid settings (check pitch and sensitivity)."); return; }
    mw_recorder_t *rec = NULL;
    if (mw_recorder_start(&rec, dc.rate, g_set.in_device, err, sizeof err) != MW_OK) {
        ui_message("Decoder", "Cannot listen.\n%s", err);
        mw_decoder_free(d);
        return;
    }
    size_t cap_max = (size_t)dc.rate * MAX_CAPTURE_SECONDS, cap_n = 0;
    int16_t *cap = malloc(cap_max * sizeof *cap);
    int16_t block[4096];
    char note[200] = "";
    double note_until = 0, last_draw = 0;
    const double t0 = mw_now_seconds();

    ui_clear();
    for (;;) {
        size_t got;
        while ((got = mw_recorder_read(rec, block, sizeof block / sizeof block[0])) > 0) {
            mw_decoder_feed(d, block, got);
            if (cap && cap_n + got <= cap_max) { memcpy(cap + cap_n, block, got * sizeof block[0]); cap_n += got; }
        }
        int k = term_poll_key();
        if (k == 'q' || k == 'Q') break;
        if (k == 'c' || k == 'C') { mw_decoder_reset(d); snprintf(note, sizeof note, "Cleared."); note_until = mw_now_seconds() + 3; }
        if (k == 'w' || k == 'W') {
            char name[80], abs[600];
            ui_timestamp_name("morse_decoded", "txt", name, sizeof name);
            FILE *f = fopen(name, "wb");
            if (f && fwrite(d->text, 1, d->text_len, f) == d->text_len && fputc('\n', f) != EOF && fclose(f) == 0) {
                ui_abs_path(name, abs, sizeof abs);
                snprintf(note, sizeof note, "Text saved to %.150s", abs);
            } else { snprintf(note, sizeof note, "Could not write %s", name); if (f) fclose(f); }
            note_until = mw_now_seconds() + 6;
        }
        if ((k == 'r' || k == 'R') && cap) {
            char name[80], abs[600];
            ui_timestamp_name("morse_mic", "wav", name, sizeof name);
            if (mw_wav_write(name, cap, cap_n, dc.rate) == MW_OK) {
                ui_abs_path(name, abs, sizeof abs);
                snprintf(note, sizeof note, "Recording saved to %.150s", abs);
            } else snprintf(note, sizeof note, "Could not write %s", name);
            note_until = mw_now_seconds() + 6;
        }

        double now = mw_now_seconds();
        if (now - last_draw >= 0.05) {
            last_draw = now;
            int cols, rows;
            term_get_size(&cols, &rows);
            ui_header("Decoder > Listening to the microphone");
            ui_line(7, C_DIM "  Input: %.60s   \xC2\xB7   pitch %.0f Hz   \xC2\xB7   sensitivity %d" C_RESET,
                    mw_audio_device_name(g_set.in_device, 0), dc.tone_hz, dc.sensitivity);

            const char *hint;
            if (now - t0 > 2.0 && d->rms_dbfs < -75.0)
                hint = C_RED "No sound from the microphone. Check the input device (Settings) and Windows microphone permission." C_RESET;
            else if (d->beeps == 0 && d->tone_on == 0)
                hint = C_YELLOW "Waiting for beeps ..." C_RESET;
            else if (d->tone_on) hint = C_GREEN "Receiving" C_RESET;
            else if (d->seconds_since_tone > 8.0) hint = C_DIM "Idle (no beep for a while)" C_RESET;
            else hint = C_CYAN "Listening" C_RESET;
            ui_line(8, "  Status: %s", hint);

            char bar[200];
            double frac = (d->rms_dbfs + 80.0) / 80.0;
            term_progress_bar(bar, sizeof bar, frac, 30);
            ui_line(10, "  Input level   %s %4.0f dBFS", bar, d->rms_dbfs);
            ui_line(11, "  Beep          %s   tone strength %4.0f dBFS",
                    d->tone_on ? C_INV C_GREEN "  BEEP  " C_RESET : C_DIM "  ----  " C_RESET, d->tone_dbfs);
            ui_line(12, "  Speed         %.1f WPM  (one dot \xE2\x89\x88 %.0f ms)", d->wpm, d->unit_ms);

            char recent[200] = "";
            size_t o = 0;
            int from = d->log_count > 6 ? d->log_count - 6 : 0;
            for (int i = from; i < d->log_count && o + 24 < sizeof recent; i++)
                o += (size_t)snprintf(recent + o, sizeof recent - o, " %c=%s", d->log[i].ch, d->log[i].pattern);
            ui_line(13, "  Letter now    " C_BOLD "%-8s" C_RESET "  recent:%s", d->partial, recent);
            ui_line(15, C_CYAN "  Decoded message" C_RESET "   (%u letters, %u words)", d->letters, d->words);
            int last = rows - 3;
            draw_text(d->text, d->text_len, 16, last < 19 ? 19 : last, cols);
            if (note[0] && now < note_until) ui_line(rows - 1, C_GREEN "  %s" C_RESET, note);
            else ui_line(rows - 1, "");
            ui_footer("Q = back   C = clear   W = save text   R = save recording (WAV)");
            term_flush();
        }
        mw_sleep_ms(5);
    }
    mw_recorder_stop(rec);
    mw_decoder_free(d);
    free(cap);
}

/* ---- decoding a WAV file --------------------------------------------------------------- */

static void show_result(const char *title, const mw_decoder_t *d, double hz, double seconds, const char *source)
{
    ui_clear();
    int cols, rows;
    term_get_size(&cols, &rows);
    ui_header(title);
    ui_line(8, "  Source:  %.70s", source);
    ui_line(9, "  Audio:   %.1f s  \xC2\xB7  beep pitch %.0f Hz  \xC2\xB7  speed about %.1f WPM", seconds, hz, d->wpm);
    ui_line(10, "  Found:   %u beeps  \xC2\xB7  %u letters  \xC2\xB7  %u words%s", d->beeps, d->letters, d->words,
            d->unknown_letters ? "   " C_YELLOW "(some patterns were not letters, shown as #)" C_RESET : "");
    ui_line(12, C_CYAN "  Decoded message" C_RESET);
    draw_text(d->text, d->text_len, 13, rows - 5 < 16 ? 16 : rows - 5, cols);
    ui_line(rows - 2, "  " C_BOLD "S" C_RESET " = save the text to a file     any other key = back");
    ui_footer("");
    term_flush();
    int k = ui_wait_key();
    if (k == 's' || k == 'S') {
        char name[80], abs[600];
        ui_timestamp_name("morse_decoded", "txt", name, sizeof name);
        FILE *f = fopen(name, "wb");
        if (f && fwrite(d->text, 1, d->text_len, f) == d->text_len && fputc('\n', f) != EOF && fclose(f) == 0) {
            ui_abs_path(name, abs, sizeof abs);
            ui_message(title, "Text saved to:\n%s", abs);
        } else {
            if (f) fclose(f);
            ui_message(title, "Could not write '%s'.", name);
        }
    }
}

static void decode_file(void)
{
    ui_clear();
    ui_header("Decoder > WAV file");
    ui_line(8, "  Decodes a recorded Morse .wav without playing any sound.");
    ui_line(9, "  Type the path of the .wav file. Drag the file into this window to paste its path.");
    char path[600];
    ui_prompt(11, "  File: ", path, sizeof path);
    if (!path[0]) return;

    int16_t *x = NULL;
    size_t n = 0;
    uint32_t rate = 0;
    int rc = mw_wav_read(path, &x, &n, &rate);
    if (rc != MW_OK) {
        ui_message("Decoder", "Cannot read '%s' (%s).\nOnly uncompressed 16-bit PCM .wav files are supported.", path, mw_strerror(rc));
        return;
    }
    if (rate < 8000 || rate > 192000) {
        ui_message("Decoder", "Unsupported sample rate (%u Hz).", rate);
        free(x);
        return;
    }
    ui_line(13, "  Analysing ...");
    term_flush();

    double hz = mw_detect_tone_hz(x, n, rate);
    if (hz <= 0.0) {
        ui_message("Decoder", "No Morse beeps were found in this file (it is silent or too quiet).");
        free(x);
        return;
    }
    mw_dec_cfg_t dc;
    settings_dec_cfg(&dc);
    dc.rate = rate;
    dc.tone_hz = hz;
    mw_decoder_t *d = NULL;
    char *text = NULL;
    rc = mw_decode_samples(x, n, &dc, &text, &d);
    if (rc != MW_OK || !d) {
        ui_message("Decoder", "Cannot decode: %s", mw_strerror(rc));
        free(x); free(text);
        return;
    }
    if (d->beeps == 0) {
        ui_message("Decoder", "A tone near %.0f Hz was found but it never formed Morse beeps.\n"
                              "Try a higher sensitivity in Settings.", hz);
    } else {
        show_result("Decoder > Result", d, hz, (double)n / rate, path);
    }
    mw_decoder_free(d);
    free(text);
    free(x);
}

/* ---- Decoder menu -------------------------------------------------------------------------- */

void ui_decoder(void)
{
    for (;;) {
        ui_clear();
        ui_header("Decoder   Morse beeps  \xE2\x86\x92  text");
        ui_line(8,  "   " C_BOLD C_GREEN "[1]" C_RESET "  Listen (microphone)   decode beeps from the air, live");
        ui_line(10, "   " C_BOLD C_GREEN "[2]" C_RESET "  Decode a WAV file     read a .wav directly, no sound is played");
        ui_line(12, "   " C_BOLD C_GREEN "[3]" C_RESET "  Back");
        ui_line(14, C_DIM "   Pitch %.0f Hz (live mode)  \xC2\xB7  Sensitivity %d   (change in Settings)" C_RESET,
                g_set.tone_hz, g_set.sensitivity);
        ui_footer("Press 1, 2 or 3");
        term_flush();
        int k = ui_wait_key();
        if (k == '1') live_listen();
        else if (k == '2') decode_file();
        else if (k == '3' || k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
    }
}
