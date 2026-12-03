/* morsewave.h -- project-wide constants, error codes and tiny utilities. */
#ifndef MORSEWAVE_H
#define MORSEWAVE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define MW_VERSION_STRING "1.0"

/* ---- signal defaults ----------------------------------------------------- */
#define MW_DEFAULT_RATE      44100u
#define MW_DEFAULT_TONE_HZ   800.0     /* the pitch of the beeps                    */
#define MW_DEFAULT_WPM       15.0      /* words per minute (PARIS timing)           */
#define MW_MIN_WPM           5.0
#define MW_MAX_WPM           40.0
#define MW_DEFAULT_VOLUME    0.60      /* 0..1 of full scale                        */
#define MW_MIN_TONE_HZ       300.0
#define MW_MAX_TONE_HZ       2500.0
#define MW_LEAD_SECONDS      1.0       /* silence before the first beep             */
#define MW_TAIL_SECONDS      1.0       /* silence after the last beep               */

/* ---- error codes --------------------------------------------------------- */
typedef enum {
    MW_OK = 0,
    MW_ERR_IO = -1,          /* file could not be opened / read / written   */
    MW_ERR_FORMAT = -2,      /* not a valid / supported WAV file            */
    MW_ERR_TOO_LARGE = -3,   /* message or file too large                   */
    MW_ERR_PARAM = -4,       /* invalid parameter                           */
    MW_ERR_MEMORY = -5,
    MW_ERR_AUDIO = -6,       /* audio backend failure                       */
    MW_ERR_EMPTY = -7        /* nothing that can be sent as Morse code      */
} mw_status_t;

const char *mw_strerror(int status);

/* ---- utilities (common.c) ------------------------------------------------ */
double mw_now_seconds(void);          /* monotonic wall clock                  */
void   mw_sleep_ms(unsigned ms);
double mw_amp_to_dbfs(double amp);    /* 20*log10(amp/32768), -120 floor       */

#endif
