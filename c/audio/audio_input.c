/* audio_input.c -- PortAudio microphone capture into a lock-free ring buffer.
 *
 * The PortAudio callback (audio thread) only copies samples into the ring; the
 * decoder runs in the main thread and drains it with mw_recorder_read().
 */
#include "audio.h"
#include <stdlib.h>
#include <string.h>

#ifdef MW_HAVE_PORTAUDIO
/* ---- test hook: MORSEWAVE_FAKE_INPUT=<file.wav> ------------------------------------
 * Makes the "microphone" play back a WAV file in real time, so the live decoder
 * screen can be exercised on a machine without audio hardware (used by the
 * automated interface test).  Not meant for normal use. */
typedef struct { int16_t *x; size_t n, pos; double t0; uint32_t rate; } fake_input_t;

static fake_input_t *fake_open(uint32_t rate)
{
    const char *path = getenv("MORSEWAVE_FAKE_INPUT");
    if (!path || !*path) return NULL;
    fake_input_t *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    uint32_t wav_rate = 0;
    if (mw_wav_read(path, &f->x, &f->n, &wav_rate) != MW_OK || wav_rate != rate) { free(f->x); free(f); return NULL; }
    f->rate = rate;
    f->t0 = mw_now_seconds();
    return f;
}

static size_t fake_read(fake_input_t *f, int16_t *dst, size_t max)
{
    size_t target = (size_t)((mw_now_seconds() - f->t0) * f->rate);
    if (target > f->n) target = f->n;
    size_t take = target > f->pos ? target - f->pos : 0;
    if (take > max) take = max;
    memcpy(dst, f->x + f->pos, take * sizeof *dst);
    f->pos += take;
    return take;
}

#include <portaudio.h>
#include <stdatomic.h>

#define RING_SAMPLES (1u << 20)               /* ~23 s at 44.1 kHz */

struct mw_recorder {
    fake_input_t *fake;
    PaStream *stream;
    int16_t *ring;
    atomic_size_t head, tail;                 /* total samples written / read */
    atomic_uint overruns;
    int channels;
};

static int rec_callback(const void *inv, void *out, unsigned long frames,
                        const PaStreamCallbackTimeInfo *ti, PaStreamCallbackFlags fl, void *user)
{
    (void)out; (void)ti; (void)fl;
    mw_recorder_t *r = user;
    const int16_t *in = inv;
    if (!in) return paContinue;
    size_t head = atomic_load(&r->head), tail = atomic_load(&r->tail);
    size_t space = RING_SAMPLES - (head - tail);
    if (frames > space) { atomic_fetch_add(&r->overruns, 1); frames = (unsigned long)space; }
    for (unsigned long i = 0; i < frames; i++) {
        int v = in[i * r->channels];
        if (r->channels > 1) v = (v + in[i * r->channels + 1]) / 2;       /* mix to mono */
        r->ring[(head + i) & (RING_SAMPLES - 1)] = (int16_t)v;
    }
    atomic_store(&r->head, head + frames);
    return paContinue;
}

int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    *out = NULL;
    if (mw_audio_init(err, errcap) != MW_OK) return MW_ERR_AUDIO;
    fake_input_t *fk = fake_open(rate);
    if (fk) {
        mw_recorder_t *r = calloc(1, sizeof *r);
        if (!r) { free(fk->x); free(fk); return MW_ERR_MEMORY; }
        r->fake = fk;
        *out = r;
        return MW_OK;
    }
    int dev = device >= 0 ? device : mw_audio_default_input();
    if (dev < 0) {
        snprintf(err, errcap, "No microphone (audio input device) is available. Check that one is "
                              "connected and that microphone access is allowed (see README).");
        return MW_ERR_AUDIO;
    }
    const PaDeviceInfo *di = Pa_GetDeviceInfo(dev);
    if (!di || di->maxInputChannels < 1) {
        snprintf(err, errcap, "Device %d cannot record (no input channels). Use --list-devices.", dev);
        return MW_ERR_AUDIO;
    }
    mw_recorder_t *r = calloc(1, sizeof *r);
    if (!r) return MW_ERR_MEMORY;
    r->ring = malloc(RING_SAMPLES * sizeof(int16_t));
    if (!r->ring) { free(r); return MW_ERR_MEMORY; }

    PaError e = paInvalidDevice;
    for (int ch = 1; ch <= 2 && ch <= di->maxInputChannels; ch++) {
        PaStreamParameters sp = { dev, ch, paInt16, di->defaultHighInputLatency, NULL };
        r->channels = ch;
        e = Pa_OpenStream(&r->stream, &sp, NULL, rate, paFramesPerBufferUnspecified, paClipOff,
                          rec_callback, r);
        if (e == paNoError) break;
    }
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot open microphone '%s' at %u Hz: %s. If it is blocked, enable "
                              "microphone access for desktop apps in Windows privacy settings.",
                 di->name, rate, Pa_GetErrorText(e));
        free(r->ring); free(r);
        return MW_ERR_AUDIO;
    }
    e = Pa_StartStream(r->stream);
    if (e != paNoError) {
        snprintf(err, errcap, "Cannot start microphone capture: %s", Pa_GetErrorText(e));
        Pa_CloseStream(r->stream); free(r->ring); free(r);
        return MW_ERR_AUDIO;
    }
    *out = r;
    return MW_OK;
}

size_t mw_recorder_read(mw_recorder_t *r, int16_t *dst, size_t max)
{
    if (r->fake) return fake_read(r->fake, dst, max);
    size_t head = atomic_load(&r->head), tail = atomic_load(&r->tail);
    size_t n = head - tail;
    if (n > max) n = max;
    for (size_t i = 0; i < n; i++) dst[i] = r->ring[(tail + i) & (RING_SAMPLES - 1)];
    atomic_store(&r->tail, tail + n);
    return n;
}

uint32_t mw_recorder_overruns(const mw_recorder_t *r)
{
    return atomic_load((atomic_uint *)&r->overruns);
}

void mw_recorder_stop(mw_recorder_t *r)
{
    if (!r) return;
    if (r->fake) { free(r->fake->x); free(r->fake); free(r); return; }
    Pa_AbortStream(r->stream);
    Pa_CloseStream(r->stream);
    free(r->ring);
    free(r);
}

#else  /* ---- built without PortAudio ---------------------------------------- */

int mw_recorder_start(mw_recorder_t **out, uint32_t rate, int device, char *err, size_t errcap)
{
    (void)rate; (void)device; *out = NULL;
    return mw_audio_init(err, errcap);
}
size_t mw_recorder_read(mw_recorder_t *r, int16_t *d, size_t m) { (void)r; (void)d; (void)m; return 0; }
uint32_t mw_recorder_overruns(const mw_recorder_t *r) { (void)r; return 0; }
void mw_recorder_stop(mw_recorder_t *r) { (void)r; }
#endif
