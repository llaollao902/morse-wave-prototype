/* terminal.h -- ANSI terminal control. */
#ifndef MW_TERMINAL_H
#define MW_TERMINAL_H

#include "morsewave.h"

#define MW_MAX_SCREEN_ROWS 80

/* Enters the alternate screen, hides the cursor, enables ANSI on Windows and
 * puts input in non-blocking raw mode.  term_shutdown() undoes everything and
 * is also registered with atexit(). */
void term_init(void);
void term_shutdown(void);
int  term_is_interactive(void);              /* stdin and stdout are terminals */
void term_get_size(int *cols, int *rows);
int  term_poll_key(void);                    /* -1 if no key, else the character */
void term_wait_ms(unsigned ms);

/* Line-cached drawing: only lines whose text changed are rewritten. */
void term_put_line(int row, const char *text);   /* row is 1-based            */
void term_clear_below(int first_row);            /* blank cached lines >= first_row */
void term_invalidate(void);                      /* force a full repaint      */
void term_flush(void);

/* Blocking line input shown at `row` (temporarily leaves raw mode). */
int  term_read_line(int row, const char *prompt, char *buf, size_t cap);

/* "[#####-----]" style bar, UTF-8 block characters when `utf8`. */
void term_progress_bar(char *dst, size_t cap, double fraction, int width);

#endif
