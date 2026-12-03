/* morse.h -- the Morse code table and text <-> dots-and-dashes conversion. */
#ifndef MW_MORSE_H
#define MW_MORSE_H

#include "morsewave.h"
#include "asm_interface.h"

#define MW_MORSE_MAX_ELEMENTS 8      /* longest pattern in the table is 7 ($)     */
#define MW_UNKNOWN_CHAR       '#'    /* shown by the decoder for a pattern with no meaning */

/* mw_morse_pattern(ch) -> pattern or NULL, and mw_morse_char(pattern, len) -> char or 0
 * are assembly routines (asm/common/morse_table.asm); see asm_interface.h. */

/* True if `ch` can be sent (letter, digit, listed punctuation, space, newline, tab). */
int mw_morse_supported(int ch);

/* Converts text to Morse notation: letters separated by one space, words by " / ".
 *   "SOS HI" -> "... --- ... / .... .."
 * Characters with no Morse code are skipped; *skipped (optional) counts them and
 * `bad` (optional, `badcap` bytes) receives up to a few of them as a string.
 * Returns the number of characters of notation written (never more than cap-1). */
size_t mw_morse_encode(const char *text, char *notation, size_t cap,
                       size_t *skipped, char *bad, size_t badcap);

/* Number of table entries and the n-th entry (thin wrappers over mw_morse_count/mw_morse_record). */
int mw_morse_table_size(void);
void mw_morse_table_entry(int index, int *ch, const char **pattern);

#endif
