/* ui_encoder.c -- the Encoder screens: text file or typed message. */
#define _POSIX_C_SOURCE 200809L
#include "ui.h"
#include "settings.h"
#include "audio.h"
#include "encoder.h"
#include "decoder.h"
#include "morse.h"
#include <stdlib.h>
#include <string.h>

#define MAX_TYPED 4096

/* ---- playback of a finished WAV buffer ------------------------------------------- */

static void play_samples(const int16_t *s, size_t n, uint32_t rate)
{
    char err[300];
    if (!mw_audio_available()) {
        ui_message("Encoder", "Playing needs PortAudio, which this build does not have.\n"
                              "The .wav file was saved; open it in any media player.");
        return;
    }
    ui_clear();
    ui_header("Encoder > Playing");
    ui_line(8, "  Output: %.70s", mw_audio_device_name(g_set.out_device, 1));
    ui_line(9, "  Place the laptops so the speaker faces the other laptop's microphone.");
    for (int c = 3; c >= 1; c--) {
        ui_line(11, C_YELLOW "  Starting in %d ...   (Q = cancel)" C_RESET, c);
        term_flush();
        for (int t = 0; t < 50; t++) {
            int k = term_poll_key();
            if (k == 'q' || k == 'Q') return;
            mw_sleep_ms(20);
        }
    }
    mw_player_t *p = NULL;
    if (mw_player_start(&p, s, n, rate, g_set.out_device, err, sizeof err) != MW_OK) {
        ui_message("Encoder", "Cannot play the sound.\n%s", err);
        return;
    }
    double total = (double)n / rate;
    for (;;) {
        size_t pos = mw_player_position(p);
        char bar[200];
        term_progress_bar(bar, sizeof bar, n ? (double)pos / (double)n : 1.0, 40);
        ui_line(11, C_GREEN "  Transmitting  " C_RESET "%s  %4.1f / %.1f s", bar, (double)pos / rate, total);
        ui_footer("Q = stop");
        term_flush();
        if (mw_player_finished(p)) break;
        int k = term_poll_key();
        if (k == 'q' || k == 'Q') break;
        mw_sleep_ms(40);
    }
    mw_player_stop(p);
    ui_line(11, C_GREEN "  Finished." C_RESET "%60s", "");
    term_flush();
    mw_sleep_ms(500);
}

/* ---- convert, show, save, play ---------------------------------------------------- */

static void convert_and_offer(const char *text, const char *source)
{
    mw_enc_cfg_t cfg;
    settings_enc_cfg(&cfg);
    int16_t *pcm = NULL;
    size_t n = 0;
    mw_enc_report_t rep;
    int rc = mw_encode_text(text, &cfg, &pcm, &n, &rep);
    if (rc != MW_OK) {
        if (rc == MW_ERR_EMPTY) {
            char list[64] = "";
            if (rep.skipped_list[0]) snprintf(list, sizeof list, " (%s)", rep.skipped_list);
            ui_message("Encoder", "Nothing can be sent as Morse code%s.\nUse letters, digits, spaces or punctuation like . , ? ! ( ) : ; = + - / @ & \" '", list);
        } else if (rc == MW_ERR_TOO_LARGE) {
            ui_message("Encoder", "The message would take longer than 20 minutes to send.\nUse a shorter text or a higher speed (Settings).");
        } else {
            ui_message("Encoder", "Could not make the audio: %s", mw_strerror(rc));
        }
        free(rep.notation);
        return;
    }

    ui_clear();
    ui_header("Encoder > Result");
    char preview[80];
    size_t k = 0;
    for (const char *p = text; *p && k < 60; p++) preview[k++] = (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p;
    preview[k] = '\0';
    ui_line(8, "  Source:   %s", source);
    ui_line(9, "  Message:  %s%s", preview, strlen(text) > k ? "..." : "");
    ui_line(11, "  Morse code:");
    char lines[4][128];
    int nl = 0;
    ui_wrap(rep.notation, 68, lines, 4, &nl);
    for (int i = 0; i < nl; i++) ui_line(12 + i, C_CYAN "    %s%s" C_RESET, lines[i],
                                         (i == 3 && strlen(rep.notation) > 4 * 60) ? " ..." : "");
    ui_line(17, "  %zu beeps  \xC2\xB7  %.1f seconds  \xC2\xB7  %.1f WPM  \xC2\xB7  %.0f Hz", rep.beeps, rep.seconds, cfg.wpm, cfg.tone_hz);
    if (rep.skipped)
        ui_line(18, C_YELLOW "  Not sent (no Morse code for them): %zu character(s) %s" C_RESET, rep.skipped, rep.skipped_list);

    char def[64], name[400], prompt[200];
    ui_timestamp_name("morse", "wav", def, sizeof def);
    snprintf(prompt, sizeof prompt, "  Save as (Enter = %s): ", def);
    ui_prompt(20, prompt, name, sizeof name);
    if (!name[0]) snprintf(name, sizeof name, "%s", def);
    if (!strchr(name, '.')) strncat(name, ".wav", sizeof name - strlen(name) - 1);
    int wr = mw_wav_write(name, pcm, n, cfg.rate);
    if (wr != MW_OK) {
        ui_message("Encoder", "Could not write '%s': %s", name, mw_strerror(wr));
    } else {
        char abs[600];
        ui_abs_path(name, abs, sizeof abs);
        ui_line(20, C_GREEN "  Saved: " C_RESET "%.200s", abs);
        if (ui_yes_no(22, "  Play it through the speaker now?", 1)) play_samples(pcm, n, cfg.rate);
    }
    free(pcm);
    free(rep.notation);
}

static void mode_file(void)
{
    ui_clear();
    ui_header("Encoder > Text file");
    ui_line(8, "  Type the path of a text file (.txt). Drag the file into this window to paste its path.");
    char path[600];
    ui_prompt(10, "  File: ", path, sizeof path);
    if (!path[0]) return;
    char *text = NULL;
    int rc = mw_load_text_file(path, &text);
    if (rc != MW_OK) {
        ui_message("Encoder", "Cannot read '%s': %s", path, mw_strerror(rc));
        return;
    }
    char src[700];
    snprintf(src, sizeof src, "file %.80s (%zu characters)", path, strlen(text));
    convert_and_offer(text, src);
    free(text);
}

static void mode_typed(void)
{
    ui_clear();
    ui_header("Encoder > Type a message");
    ui_line(8, "  Type your message and press Enter (letters, digits and punctuation).");
    static char text[MAX_TYPED];
    ui_prompt(10, "  Message: ", text, sizeof text);
    if (!text[0]) return;
    char src[80];
    snprintf(src, sizeof src, "typed message (%zu characters)", strlen(text));
    convert_and_offer(text, src);
}

/* ---- Encoder menu ---------------------------------------------------------------------- */

void ui_encoder(void)
{
    for (;;) {
        ui_clear();
        ui_header("Encoder   text  \xE2\x86\x92  Morse beeps");
        ui_line(8,  "   " C_BOLD C_GREEN "[1]" C_RESET "  Text file            read a message from a .txt file, make a .wav");
        ui_line(10, "   " C_BOLD C_GREEN "[2]" C_RESET "  Type a message       type the text here, make a .wav");
        ui_line(12, "   " C_BOLD C_GREEN "[3]" C_RESET "  Back");
        ui_line(14, C_DIM "   Speed %.1f WPM  \xC2\xB7  Pitch %.0f Hz  \xC2\xB7  Volume %.0f%%   (change in Settings)" C_RESET,
                g_set.wpm, g_set.tone_hz, g_set.volume * 100.0);
        ui_footer("Press 1, 2 or 3");
        term_flush();
        int k = ui_wait_key();
        if (k == '1') mode_file();
        else if (k == '2') mode_typed();
        else if (k == '3' || k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
    }
}
