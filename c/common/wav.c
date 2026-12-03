/* wav.c -- minimal 16-bit PCM WAV reader/writer (debugging and offline decoding). */
#include "audio.h"
#include <stdlib.h>
#include <string.h>

/* header writing and field loading are assembly (asm/encoder/wavhdr.asm) */
#include "asm_interface.h"
#define get32(p) mw_load_le32(p)
#define get16(p) mw_load_le16(p)

int mw_wav_write(const char *path, const int16_t *s, size_t n, uint32_t rate)
{
    FILE *f = fopen(path, "wb");
    if (!f) return MW_ERR_IO;
    uint8_t h[44];
    mw_wav_header(h, (uint32_t)n, rate);                /* asm */
    uint32_t bytes = (uint32_t)(n * 2);
    (void)bytes;
    int ok = fwrite(h, 1, 44, f) == 44;
    /* samples are little-endian on every platform we target (x86-64) */
    ok = ok && fwrite(s, 2, n, f) == n;
    ok = (fclose(f) == 0) && ok;
    return ok ? MW_OK : MW_ERR_IO;
}

int mw_wav_read(const char *path, int16_t **samples, size_t *n, uint32_t *rate)
{
    FILE *f = fopen(path, "rb");
    if (!f) return MW_ERR_IO;
    uint8_t h[12];
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        fclose(f); return MW_ERR_FORMAT;
    }
    uint32_t channels = 0, bits = 0, fmt = 0, sr = 0;
    uint8_t ck[8];
    while (fread(ck, 1, 8, f) == 8) {
        uint32_t len = get32(ck + 4);
        if (!memcmp(ck, "fmt ", 4)) {
            uint8_t b[16];
            if (len < 16 || fread(b, 1, 16, f) != 16) { fclose(f); return MW_ERR_FORMAT; }
            fmt = get16(b); channels = get16(b + 2); sr = get32(b + 4); bits = get16(b + 14);
            if (len > 16) fseek(f, (long)(len - 16 + (len & 1)), SEEK_CUR);
        } else if (!memcmp(ck, "data", 4)) {
            if (fmt != 1 || bits != 16 || channels < 1 || channels > 2) { fclose(f); return MW_ERR_FORMAT; }
            size_t frames = len / (2 * channels);
            int16_t *out = malloc((frames ? frames : 1) * sizeof(int16_t));
            int16_t *raw = malloc((frames ? frames : 1) * channels * sizeof(int16_t));
            if (!out || !raw) { free(out); free(raw); fclose(f); return MW_ERR_MEMORY; }
            size_t got = fread(raw, 2 * channels, frames, f);
            fclose(f);
            for (size_t i = 0; i < got; i++)
                out[i] = channels == 1 ? raw[i] : (int16_t)(((int)raw[2*i] + raw[2*i+1]) / 2);
            free(raw);
            *samples = out; *n = got; *rate = sr;
            return MW_OK;
        } else {
            fseek(f, (long)(len + (len & 1)), SEEK_CUR);
        }
    }
    fclose(f);
    return MW_ERR_FORMAT;
}
