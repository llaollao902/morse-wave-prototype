/* encoder.h -- text -> Morse audio (WAV samples), and the live-key tone generator. */
#ifndef MW_ENCODER_H
#define MW_ENCODER_H

#include "morsewave.h"
#include "asm_interface.h"

typedef struct {
    uint32_t rate;       /* sample rate, Hz                                 */
    double   tone_hz;    /* beep pitch                                      */
    double   wpm;        /* speed in words per minute (PARIS: unit = 1.2/wpm s) */
    double   volume;     /* 0..1 of full scale                              */
    double   lead_s;     /* silence before the first beep                   */
    double   tail_s;     /* silence after the last beep                     */
} mw_enc_cfg_t;

typedef struct {
    size_t   characters;     /* characters that were turned into Morse        */
    size_t   skipped;        /* characters with no Morse code (not sent)      */
    char     skipped_list[16];
    size_t   beeps;          /* dots + dashes                                 */
    double   seconds;        /* total length of the audio                     */
    char    *notation;       /* malloc'd ".... . .-.. .-.. ---" text; free() it */
} mw_enc_report_t;

void mw_enc_cfg_default(mw_enc_cfg_t *c);
int  mw_enc_cfg_valid(const mw_enc_cfg_t *c);            /* MW_OK or MW_ERR_PARAM */

/* Length of one Morse "unit" (one dot) in seconds: 1.2 / wpm. */
double mw_unit_seconds(double wpm);

/* Converts text to Morse audio.  On success *samples (malloc'd, free it) holds
 * *n mono int16 samples.  `report` (optional) is filled in; free report->notation. */
int mw_encode_text(const char *text, const mw_enc_cfg_t *cfg,
                   int16_t **samples, size_t *n, mw_enc_report_t *report);

/* Same, from notation text (".-" / " " / " / ") instead of plain text. */
int mw_render_notation(const char *notation, const mw_enc_cfg_t *cfg,
                       int16_t **samples, size_t *n, size_t *beeps);

/* Reads a whole text file (up to 1 MB) into a malloc'd, NUL-terminated string. */
int mw_load_text_file(const char *path, char **text);

/* ---- live keying: a tone that follows a gate (key up / key down) ---------- */
typedef struct {
    mw_osc_t  osc;
    mw_ramp_t ramp;
    uint32_t  rate;
    int       key_down;
} mw_tonegen_t;

void mw_tonegen_init(mw_tonegen_t *g, uint32_t rate, double tone_hz, double volume);
void mw_tonegen_set_key(mw_tonegen_t *g, int down);       /* glides in/out over ~5 ms */
/* Produces n samples: the tone multiplied by the gliding gain (assembly). */
void mw_tonegen_render(mw_tonegen_t *g, int16_t *out, size_t n);

#endif
