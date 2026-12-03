/* audio_output.c -- PortAudio backend: device enumeration and speaker playback.
 *
 * Built without PortAudio (MW_HAVE_PORTAUDIO undefined) every function reports
 * "not available" so the WAV-file modes of the programs still work.
 */
#include "audio.h"
#include "encoder.h"
#include <stdlib.h>
#include <string.h>

#ifdef MW_HAVE_PORTAUDIO
#include <portaudio.h>
#include <stdatomic.h>

/* Test hook: MORSEWAVE_FAKE_OUTPUT=1 pretends a speaker exists (nothing is played),
 * so the playback and live-keying screens can be exercised without audio hardware. */
static int fake_output(void) { const char *e = getenv("MORSEWAVE_FAKE_OUTPUT"); return e && *e == '1'; }

int mw_audio_available(void) { return 1; }

static int g_pa_ready;

int mw_audio_init(char *err, size_t errcap)
{
    if (g_pa_ready) return MW_OK;
    PaError e = Pa_Initialize();
    if (e != paNoError) {
        if (err) snprintf(err, errcap, "PortAudio initialisation failed: %s", Pa_GetErrorText(e));
        return MW_ERR_AUDIO;
    }
    g_pa_ready = 1;
    return MW_OK;
}

void mw_audio_terminate(void)
{
    if (g_pa_ready) { Pa_Terminate(); g_pa_ready = 0; }
}

int mw_audio_default_output(void)
{
    if (!g_pa_ready) return -1;
    PaDeviceIndex d = Pa_GetDefaultOutputDevice();
    return d == paNoDevice ? -1 : (int)d;
}

int mw_audio_default_input(void)
{
    if (!g_pa_ready) return -1;
    PaDeviceIndex d = Pa_GetDefaultInputDevice();
    return d == paNoDevice ? -1 : (int)d;
}

const char *mw_audio_device_name(int index, int output)
{
    if (!g_pa_ready) return "(audio not initialised)";
    if (index < 0) index = output ? mw_audio_default_output() : mw_audio_default_input();
    if (index < 0) return "(none)";
    const PaDeviceInfo *di = Pa_GetDeviceInfo(index);
    return di ? di->name : "(none)";
}

void mw_audio_list_devices(FILE *out)
{
    if (!g_pa_ready) { fprintf(out, "Audio backend not initialised.\n"); return; }
    int n = Pa_GetDeviceCount();
    int din = mw_audio_default_input(), dout = mw_audio_default_output();
    fprintf(out, "Audio devices (use the number with --device):\n");
    for (int i = 0; i < n; i++) {
        const PaDeviceInfo *di = Pa_GetDeviceInfo(i);
        if (!di) continue;
        const PaHostApiInfo *ha = Pa_GetHostApiInfo(di->hostApi);
        fprintf(out, "  [%2d] %-44.44s %-14.14s in:%d out:%d %5.0f Hz%s%s\n", i, di->name,
                ha ? ha->name : "?", di->maxInputChannels, di->maxOutputChannels,
                di->defaultSampleRate, i == din ? "  <default input>" : "",
                i == dout ? "  <default output>" : "");
    }
    if (n <= 0) fprintf(out, "  (no audio devices found)\n");
}

/* ---- playback -------------------------------------------------------------- */

struct mw_player {
    PaStream *stream;
    const int16_t *samples;
    size_t n;
    atomic_size_t pos;
    int channels;
    double latency_samples;
    int fake; double t0; uint32_t rate;
};

static int play_callback(const void *in, void *outv, unsigned long frames,
                         const PaStreamCallbackTimeInfo *ti, PaStreamCallbackFlags fl, void *user)
{
    (void)in; (void)ti; (void)fl;
    mw_player_t *p = user;
    int16_t *out = outv;
    size_t pos = atomic_load(&p->pos);
    size_t avail = p->n > pos ? p->n - pos : 0;
    size_t take = avail < frames ? avail : frames;
    for (size_t i = 0; i < take; i++)
        for (int c = 0; c < p->channels; c++) out[i * p->channels + c] = p->samples[pos + i];
    for (size_t i = take; i < frames; i++)
        for (int c = 0; c < p->channels; c++) out[i * p->channels + c] = 0;
    atomic_store(&p->pos, pos + take);
    return take < frames ? paComplete : paContinue;
}

int mw_player_start(mw_player_t **out, const int16_t *samples, size_t n, uint32_t rate,
                    int device, char *err, size_t errcap)
{
    *out = NULL;
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;
    if (fake_output()) {
        mw_player_t *f = calloc(1, sizeof *f);
        if (!f) return MW_ERR_MEMORY;
        f->fake = 1; f->n = n; f->rate = rate; f->t0 = mw_now_seconds();
        *out = f;
        return MW_OK;
    }
    int dev = device >= 0 ? device : mw_audio_default_output();
    if (dev < 0) {
        snprintf(err, errcap, "No speaker (audio output device) is available.");
        return MW_ERR_AUDIO;
    }
    const PaDeviceInfo *di = Pa_GetDeviceInfo(dev);
    if (!di || di->maxOutputChannels < 1) {
        snprintf(err, errcap, "Device %d cannot play audio (no output channels). Use --list-devices.", dev);
        return MW_ERR_AUDIO;
    }
    mw_player_t *p = calloc(1, sizeof *p);
    if (!p) return MW_ERR_MEMORY;
    p->samples = samples; p->n = n;
    PaError e = paInvalidDevice;
    for (int ch = 1; ch <= 2 && ch <= di->maxOutputChannels; ch++) {
        PaStreamParameters sp = { dev, ch, paInt16, di->defaultHighOutputLatency, NULL };
        p->channels = ch;
        e = Pa_OpenStream(&p->stream, NULL, &sp, rate, paFramesPerBufferUnspecified, paClipOff,
                          play_callback, p);
        if (e == paNoError) break;
    }
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot open '%s' at %u Hz: %s", di->name, rate, Pa_GetErrorText(e));
        free(p);
        return MW_ERR_AUDIO;
    }
    const PaStreamInfo *si = Pa_GetStreamInfo(p->stream);
    p->latency_samples = si ? si->outputLatency * rate : 0.0;
    e = Pa_StartStream(p->stream);
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot start the audio stream: %s", Pa_GetErrorText(e));
        Pa_CloseStream(p->stream);
        free(p);
        return MW_ERR_AUDIO;
    }
    *out = p;
    return MW_OK;
}

size_t mw_player_position(const mw_player_t *p)
{
    if (p->fake) { size_t k = (size_t)((mw_now_seconds() - p->t0) * p->rate); return k > p->n ? p->n : k; }
    size_t pos = atomic_load((atomic_size_t *)&p->pos);
    double audible = (double)pos - p->latency_samples;
    if (audible < 0) return 0;
    return (size_t)audible > p->n ? p->n : (size_t)audible;
}

int mw_player_finished(const mw_player_t *p)
{
    if (p->fake) return mw_player_position(p) >= p->n;
    size_t pos = atomic_load((atomic_size_t *)&p->pos);
    if (pos < p->n) return Pa_IsStreamActive(p->stream) != 1;      /* stream died early */
    return mw_player_position(p) >= p->n || Pa_IsStreamActive(p->stream) != 1;
}

void mw_player_stop(mw_player_t *p)
{
    if (!p) return;
    if (p->fake) { free(p); return; }
    Pa_AbortStream(p->stream);
    Pa_CloseStream(p->stream);
    free(p);
}

int mw_audio_device_count(void)
{
    if (!g_pa_ready) return 0;
    int n = Pa_GetDeviceCount();
    return n < 0 ? 0 : n;
}

int mw_audio_device_info(int index, char *name, size_t cap, int *in_ch, int *out_ch)
{
    if (!g_pa_ready) return MW_ERR_AUDIO;
    const PaDeviceInfo *di = Pa_GetDeviceInfo(index);
    if (!di) return MW_ERR_PARAM;
    const PaHostApiInfo *ha = Pa_GetHostApiInfo(di->hostApi);
    if (name && cap) snprintf(name, cap, "%s (%s)", di->name, ha ? ha->name : "?");
    if (in_ch) *in_ch = di->maxInputChannels;
    if (out_ch) *out_ch = di->maxOutputChannels;
    return MW_OK;
}

/* ---- live tone ---------------------------------------------------------------- */

struct mw_tone_player {
    PaStream *stream;
    mw_tonegen_t gen;
    atomic_int key;
    int channels;
};

static int tone_callback(const void *in, void *outv, unsigned long frames,
                         const PaStreamCallbackTimeInfo *ti, PaStreamCallbackFlags fl, void *user)
{
    (void)in; (void)ti; (void)fl;
    mw_tone_player_t *p = user;
    int16_t *out = outv;
    int16_t mono[1024];
    mw_tonegen_set_key(&p->gen, atomic_load(&p->key));
    unsigned long done = 0;
    while (done < frames) {
        size_t n = frames - done > 1024 ? 1024 : (size_t)(frames - done);
        mw_tonegen_render(&p->gen, mono, n);                       /* assembly */
        for (size_t i = 0; i < n; i++)
            for (int c = 0; c < p->channels; c++) out[(done + i) * p->channels + c] = mono[i];
        done += n;
    }
    return paContinue;
}

int mw_tone_player_start(mw_tone_player_t **out, uint32_t rate, double tone_hz, double volume,
                         int device, char *err, size_t errcap)
{
    *out = NULL;
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;
    if (fake_output()) {
        mw_tone_player_t *f = calloc(1, sizeof *f);
        if (!f) return MW_ERR_MEMORY;
        *out = f;                                  /* stream == NULL: nothing is played */
        return MW_OK;
    }
    int dev = device >= 0 ? device : mw_audio_default_output();
    if (dev < 0) { snprintf(err, errcap, "No speaker (audio output device) is available."); return MW_ERR_AUDIO; }
    const PaDeviceInfo *di = Pa_GetDeviceInfo(dev);
    if (!di || di->maxOutputChannels < 1) {
        snprintf(err, errcap, "Device %d cannot play audio (no output channels).", dev);
        return MW_ERR_AUDIO;
    }
    mw_tone_player_t *p = calloc(1, sizeof *p);
    if (!p) return MW_ERR_MEMORY;
    mw_tonegen_init(&p->gen, rate, tone_hz, volume);
    atomic_init(&p->key, 0);
    PaError e = paInvalidDevice;
    for (int ch = 1; ch <= 2 && ch <= di->maxOutputChannels; ch++) {
        PaStreamParameters sp = { dev, ch, paInt16, di->defaultLowOutputLatency, NULL };
        p->channels = ch;
        e = Pa_OpenStream(&p->stream, NULL, &sp, rate, paFramesPerBufferUnspecified, paClipOff,
                          tone_callback, p);
        if (e == paNoError) break;
    }
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot open '%s' at %u Hz: %s", di->name, rate, Pa_GetErrorText(e));
        free(p);
        return MW_ERR_AUDIO;
    }
    e = Pa_StartStream(p->stream);
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot start the audio stream: %s", Pa_GetErrorText(e));
        Pa_CloseStream(p->stream);
        free(p);
        return MW_ERR_AUDIO;
    }
    *out = p;
    return MW_OK;
}

void mw_tone_player_key(mw_tone_player_t *p, int down) { if (p) atomic_store(&p->key, down != 0); }

void mw_tone_player_stop(mw_tone_player_t *p)
{
    if (!p) return;
    if (!p->stream) { free(p); return; }
    Pa_AbortStream(p->stream);
    Pa_CloseStream(p->stream);
    free(p);
}

#else  /* ---- built without PortAudio ---------------------------------------- */

int mw_audio_available(void) { return 0; }
int mw_audio_init(char *err, size_t errcap)
{
    if (err) snprintf(err, errcap, "This build has no PortAudio support (see README: install PortAudio and rebuild).");
    return MW_ERR_AUDIO;
}
void mw_audio_terminate(void) {}
void mw_audio_list_devices(FILE *out) { fprintf(out, "No PortAudio support in this build.\n"); }
int mw_audio_default_output(void) { return -1; }
int mw_audio_default_input(void) { return -1; }
const char *mw_audio_device_name(int index, int output) { (void)index; (void)output; return "(none)"; }
int mw_audio_device_count(void) { return 0; }
int mw_audio_device_info(int i, char *n, size_t c, int *a, int *b) { (void)i; (void)n; (void)c; (void)a; (void)b; return MW_ERR_AUDIO; }
int mw_tone_player_start(mw_tone_player_t **out, uint32_t r, double hz, double v, int d, char *err, size_t cap)
{
    (void)r; (void)hz; (void)v; (void)d; *out = NULL;
    return mw_audio_init(err, cap);
}
void mw_tone_player_key(mw_tone_player_t *p, int down) { (void)p; (void)down; }
void mw_tone_player_stop(mw_tone_player_t *p) { (void)p; }
int mw_player_start(mw_player_t **out, const int16_t *s, size_t n, uint32_t r, int d, char *err, size_t cap)
{
    (void)s; (void)n; (void)r; (void)d; *out = NULL;
    return mw_audio_init(err, cap);
}
size_t mw_player_position(const mw_player_t *p) { (void)p; return 0; }
int mw_player_finished(const mw_player_t *p) { (void)p; return 1; }
void mw_player_stop(mw_player_t *p) { (void)p; }
#endif
