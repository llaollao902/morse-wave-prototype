/* audio.h -- PortAudio playback/capture and WAV file helpers. */
#ifndef MW_AUDIO_H
#define MW_AUDIO_H

#include "morsewave.h"

/* ---- backend ------------------------------------------------------------- */
int         mw_audio_available(void);          /* 1 if built with PortAudio     */
int         mw_audio_init(char *err, size_t errcap);
void        mw_audio_terminate(void);
void        mw_audio_list_devices(FILE *out);
int         mw_audio_default_output(void);     /* -1 if none                    */
int         mw_audio_default_input(void);
/* Name of a device (or the default if index < 0); "(none)" if unavailable. */
const char *mw_audio_device_name(int index, int output);

/* Device listing for menus. Returns the device count (0 without PortAudio / devices).
 * mw_audio_device_info fills `name`, input and output channel counts. */
int         mw_audio_device_count(void);
int         mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch);

/* ---- playback (transmitter) --------------------------------------------- */
typedef struct mw_player mw_player_t;
/* Starts non-blocking playback of mono int16 samples. */
int    mw_player_start(mw_player_t **out, const int16_t *samples, size_t n,
                       uint32_t rate, int device, char *err, size_t errcap);
/* Samples that have actually left the speaker so far (latency-compensated). */
size_t mw_player_position(const mw_player_t *p);
int    mw_player_finished(const mw_player_t *p);
void   mw_player_stop(mw_player_t *p);          /* stops and frees               */

/* ---- live tone (spacebar keying) --------------------------------------------
 * A low-latency output stream that plays a steady beep while the key is "down".
 * The tone is generated inside the audio callback by the assembly routines. */
typedef struct mw_tone_player mw_tone_player_t;
int    mw_tone_player_start(mw_tone_player_t **out, uint32_t rate, double tone_hz, double volume,
                            int device, char *err, size_t errcap);
void   mw_tone_player_key(mw_tone_player_t *p, int down);      /* thread-safe */
void   mw_tone_player_stop(mw_tone_player_t *p);

/* ---- capture (receiver) -------------------------------------------------- */
typedef struct mw_recorder mw_recorder_t;
int      mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device,
                           char *err, size_t errcap);
/* Non-blocking: copies up to `max` captured samples, returns how many. */
size_t   mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max);
uint32_t mw_recorder_overruns(const mw_recorder_t *r);   /* dropped blocks       */
void     mw_recorder_stop(mw_recorder_t *r);

/* ---- WAV (wav.c) --------------------------------------------------------- */
int mw_wav_write(const char *path, const int16_t *samples, size_t n, uint32_t rate);
/* 16-bit PCM only; stereo is mixed to mono.  *samples is malloc'd. */
int mw_wav_read(const char *path, int16_t **samples, size_t *n, uint32_t *rate);

#endif
