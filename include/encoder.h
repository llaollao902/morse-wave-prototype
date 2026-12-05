/* encoder.h -- text -> Morse audio (WAV samples). */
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

#endif
