/* ui.h -- shared pieces of the terminal user interface. */
#ifndef MW_UI_H
#define MW_UI_H

#include "morsewave.h"
#include "terminal.h"

#define C_RESET  "\x1b[0m"
#define C_BOLD   "\x1b[1m"
#define C_DIM    "\x1b[2m"
#define C_RED    "\x1b[31m"
#define C_GREEN  "\x1b[32m"
#define C_YELLOW "\x1b[33m"
#define C_CYAN   "\x1b[36m"
#define C_INV    "\x1b[7m"

void ui_clear(void);                                   /* blank screen, forget what was drawn */
void ui_header(const char *subtitle);                  /* banner on rows 1-4, subtitle on row 5 */
void ui_line(int row, const char *fmt, ...);           /* draws one line (only if it changed)  */
void ui_footer(const char *hints);                     /* key hints on the last row            */
int  ui_wait_key(void);                                /* waits for a key, returns it          */
int  ui_prompt(int row, const char *prompt, char *buf, size_t cap);   /* line input, quotes stripped */
int  ui_yes_no(int row, const char *question, int default_yes);
void ui_message(const char *title, const char *fmt, ...);             /* message + "press a key"     */
void ui_wrap(const char *text, int width, char lines[][128], int max_lines, int *count);
void ui_timestamp_name(const char *prefix, const char *ext, char *out, size_t cap);
void ui_abs_path(const char *path, char *out, size_t cap);

void ui_main(void);                                    /* the main menu (never returns until exit) */
void ui_encoder(void);
void ui_decoder(void);
void ui_settings(void);
void ui_chart(void);

#endif
