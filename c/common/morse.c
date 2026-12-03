/* morse.c -- thin C layer over the assembly Morse module.
 *
 * The table, the lookups (mw_morse_pattern, mw_morse_char) and the text ->
 * notation conversion are in assembly (asm/common/morse_table.asm,
 * asm/encoder/text.asm).  C only adds the "which characters were rejected" list. */
#include "morse.h"
#include <string.h>

int mw_morse_supported(int ch)
{
    return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t' || mw_morse_pattern(ch) != NULL;
}

size_t mw_morse_encode(const char *text, char *out, size_t cap,
                       size_t *skipped, char *bad, size_t badcap)
{
    size_t n = mw_morse_encode_asm(text, out, cap, skipped);
    if (bad && badcap) {
        size_t nbad = 0;
        bad[0] = '\0';
        for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
            if (*p <= ' ' || *p >= 127 || mw_morse_pattern(*p)) continue;
            if (nbad + 2 < badcap && nbad < 12 && !strchr(bad, (char)*p)) {
                bad[nbad++] = (char)*p; bad[nbad] = '\0';
            }
        }
    }
    return n;
}

int mw_morse_table_size(void) { return mw_morse_count(); }

void mw_morse_table_entry(int i, int *ch, const char **pattern)
{
    const char *rec = mw_morse_record((size_t)i);
    *ch = (unsigned char)rec[0];
    *pattern = rec + 1;
}
