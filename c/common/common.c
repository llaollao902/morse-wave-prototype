#define _POSIX_C_SOURCE 200809L
/* common.c -- error strings, clock and small helpers. */
#include "morsewave.h"
#include <math.h>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <time.h>
#endif

const char *mw_strerror(int status)
{
    switch (status) {
    case MW_OK:           return "success";
    case MW_ERR_IO:       return "file could not be opened, read or written";
    case MW_ERR_FORMAT:   return "unsupported or invalid file format";
    case MW_ERR_TOO_LARGE:return "input is too large";
    case MW_ERR_PARAM:    return "invalid parameter";
    case MW_ERR_MEMORY:   return "out of memory";
    case MW_ERR_AUDIO:    return "audio device error";
    case MW_ERR_EMPTY:    return "nothing in the message can be sent as Morse code";
    default:              return "unknown error";
    }
}

double mw_now_seconds(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

void mw_sleep_ms(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec ts = { (time_t)(ms / 1000), (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
#endif
}

double mw_amp_to_dbfs(double amp)
{
    if (amp <= 1e-6) return -120.0;
    double db = 20.0 * log10(amp / 32768.0);
    return db < -120.0 ? -120.0 : db;
}
