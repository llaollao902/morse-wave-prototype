/* settings.c -- defaults and the settings screen. */
#include "settings.h"
#include "ui.h"
#include "audio.h"
#include <stdlib.h>
#include <string.h>

mw_settings_t g_set;

void settings_init(void)
{
    g_set.wpm = MW_DEFAULT_WPM;
    g_set.tone_hz = MW_DEFAULT_TONE_HZ;
    g_set.volume = MW_DEFAULT_VOLUME;
    g_set.sensitivity = 5;
    g_set.in_device = g_set.out_device = -1;
    g_set.rate = MW_DEFAULT_RATE;
}

void settings_enc_cfg(mw_enc_cfg_t *c)
{
    mw_enc_cfg_default(c);
    c->rate = g_set.rate; c->tone_hz = g_set.tone_hz; c->wpm = g_set.wpm; c->volume = g_set.volume;
}

void settings_dec_cfg(mw_dec_cfg_t *c)
{
    mw_dec_cfg_default(c);
    c->rate = g_set.rate; c->tone_hz = g_set.tone_hz;
    c->sensitivity = g_set.sensitivity; c->initial_wpm = g_set.wpm;
}

static void device_line(char *dst, size_t cap, int dev, int output)
{
    snprintf(dst, cap, "%s%s", dev < 0 ? "default: " : "", mw_audio_device_name(dev, output));
}

/* Lists devices that can play (output) or record (input) and asks for a number. */
static void pick_device(int output)
{
    ui_clear();
    ui_header(output ? "Settings > Speaker (output device)" : "Settings > Microphone (input device)");
    int row = 7, n = mw_audio_device_count(), shown = 0;
    for (int i = 0; i < n && row < 40; i++) {
        char name[160]; int in_ch = 0, out_ch = 0;
        if (mw_audio_device_info(i, name, sizeof name, &in_ch, &out_ch) != MW_OK) continue;
        if ((output ? out_ch : in_ch) < 1) continue;
        ui_line(row++, "   [%2d]  %.70s", i, name);
        shown++;
    }
    if (!shown) ui_line(row++, "   (no devices found)");
    char buf[32];
    ui_prompt(row + 1, "  Device number (Enter = system default): ", buf, sizeof buf);
    if (!buf[0]) { if (output) g_set.out_device = -1; else g_set.in_device = -1; return; }
    char *end; long v = strtol(buf, &end, 10);
    if (*end || v < 0 || v >= n) { ui_message("Settings", "'%s' is not a valid device number.", buf); return; }
    if (output) g_set.out_device = (int)v; else g_set.in_device = (int)v;
}

static void edit_number(const char *label, const char *range, double lo, double hi, double *value, double scale)
{
    char prompt[160], buf[64];
    snprintf(prompt, sizeof prompt, "  New %s (%s): ", label, range);
    ui_prompt(25, prompt, buf, sizeof buf);
    if (!buf[0]) return;
    char *end; double v = strtod(buf, &end);
    if (end == buf || *end) { ui_message("Settings", "'%s' is not a number.", buf); return; }
    v /= scale;
    if (v < lo || v > hi) { ui_message("Settings", "%s must be within %s.", label, range); return; }
    *value = v;
}

void ui_settings(void)
{
    for (;;) {
        ui_clear();
        ui_header("Settings");
        char dev[200];
        ui_line(7,  "   [1]  Speed             %5.1f WPM        " C_DIM "encoder  (5 - 40)" C_RESET, g_set.wpm);
        ui_line(8,  "   [2]  Tone pitch        %5.0f Hz         " C_DIM "both sides must use the SAME pitch" C_RESET, g_set.tone_hz);
        ui_line(9,  "   [3]  Volume            %5.0f %%          " C_DIM "encoder  (5 - 100)" C_RESET, g_set.volume * 100.0);
        ui_line(10, "   [4]  Sensitivity       %5d            " C_DIM "decoder  (1 strict ... 9 hears faint beeps)" C_RESET, g_set.sensitivity);
        device_line(dev, sizeof dev, g_set.out_device, 1);
        ui_line(11, "   [5]  Speaker           %.60s", dev);
        device_line(dev, sizeof dev, g_set.in_device, 0);
        ui_line(12, "   [6]  Microphone        %.60s", dev);
        ui_line(14, "   [B]  Back to the main menu");
        ui_line(16, C_DIM "   Tip: on both laptops keep the pitch the same. The decoder adapts to the" C_RESET);
        ui_line(17, C_DIM "   sender's speed by itself, so the speed does not have to match." C_RESET);
        ui_footer("Press a number to change a setting, B to go back");
        term_flush();
        int k = ui_wait_key();
        if (k == 'b' || k == 'B' || k == 'q' || k == 'Q') return;
        if (k == '1') edit_number("speed", "5 to 40 WPM", MW_MIN_WPM, MW_MAX_WPM, &g_set.wpm, 1.0);
        else if (k == '2') edit_number("pitch", "300 to 2500 Hz", MW_MIN_TONE_HZ, MW_MAX_TONE_HZ, &g_set.tone_hz, 1.0);
        else if (k == '3') edit_number("volume", "5 to 100 %", 0.05, 1.0, &g_set.volume, 100.0);
        else if (k == '4') {
            double v = g_set.sensitivity;
            edit_number("sensitivity", "1 to 9", 1, 9, &v, 1.0);
            g_set.sensitivity = (int)(v + 0.5);
        }
        else if (k == '5') pick_device(1);
        else if (k == '6') pick_device(0);
    }
}
