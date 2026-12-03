/* settings.h -- user settings shared by the encoder and decoder screens. */
#ifndef MW_SETTINGS_H
#define MW_SETTINGS_H

#include "encoder.h"
#include "decoder.h"

typedef struct {
    double   wpm;           /* encoder speed                                    */
    double   tone_hz;       /* beep pitch (encoder and decoder must agree)      */
    double   volume;        /* encoder loudness 0..1                            */
    int      sensitivity;   /* decoder 1..9                                     */
    int      in_device;     /* PortAudio device index, -1 = default             */
    int      out_device;
    uint32_t rate;          /* sample rate for audio                            */
} mw_settings_t;

extern mw_settings_t g_set;

void settings_init(void);
void settings_enc_cfg(mw_enc_cfg_t *c);
void settings_dec_cfg(mw_dec_cfg_t *c);

#endif
