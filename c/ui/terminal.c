/* terminal.c -- ANSI screen control, keyboard polling.
 *
 * Drawing model: the screen is a list of text lines.  term_put_line() remembers
 * what each line currently shows and only emits an escape sequence + text when
 * the content actually changed, so a progress update rewrites one or two lines
 * instead of repainting the screen (no flicker, little output).
 */
#define _POSIX_C_SOURCE 200809L
#include "terminal.h"
#include <stdlib.h>
#include <string.h>
#include <signal.h>

#ifdef _WIN32
#  include <windows.h>
#  include <conio.h>
#  include <io.h>
#  define MW_ISATTY(fd) _isatty(fd)
#else
#  include <unistd.h>
#  include <termios.h>
#  include <sys/ioctl.h>
#  define MW_ISATTY(fd) isatty(fd)
#endif

#define LINE_CAP 320

static char g_cache[MW_MAX_SCREEN_ROWS + 1][LINE_CAP];
static int  g_active;

#ifdef _WIN32
static DWORD g_old_out_mode, g_old_in_mode;
static UINT  g_old_cp;
#else
static struct termios g_old_tio;
#endif

int term_is_interactive(void) { return MW_ISATTY(0) && MW_ISATTY(1); }

static void on_signal(int sig)
{
    (void)sig;
    term_shutdown();
    _Exit(130);
}

void term_init(void)
{
    if (g_active || !term_is_interactive()) return;
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE), in = GetStdHandle(STD_INPUT_HANDLE);
    GetConsoleMode(out, &g_old_out_mode);
    GetConsoleMode(in, &g_old_in_mode);
    g_old_cp = GetConsoleOutputCP();
    SetConsoleMode(out, g_old_out_mode | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */);
    SetConsoleOutputCP(65001);                          /* UTF-8 for block characters */
#else
    struct termios t;
    tcgetattr(0, &g_old_tio);
    t = g_old_tio;
    t.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
#endif
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    atexit(term_shutdown);
    g_active = 1;
    memset(g_cache, 0, sizeof g_cache);
    fputs("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H", stdout);   /* alt screen, hide cursor */
    fflush(stdout);
}

void term_shutdown(void)
{
    if (!g_active) return;
    g_active = 0;
    fputs("\x1b[0m\x1b[?25h\x1b[?1049l", stdout);
    fflush(stdout);
#ifdef _WIN32
    SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), g_old_out_mode);
    SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), g_old_in_mode);
    SetConsoleOutputCP(g_old_cp);
#else
    tcsetattr(0, TCSANOW, &g_old_tio);
#endif
}

void term_get_size(int *cols, int *rows)
{
    int c = 80, r = 24;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        c = info.srWindow.Right - info.srWindow.Left + 1;
        r = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
#else
    struct winsize ws;
    if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) { c = ws.ws_col; r = ws.ws_row; }
#endif
    if (cols) *cols = c;
    if (rows) *rows = r;
}

int term_poll_key(void)
{
#ifdef _WIN32
    if (!_kbhit()) return -1;
    int ch = _getch();
    if (ch == 0 || ch == 0xE0) { _getch(); return -1; }   /* swallow arrow/function keys */
    return ch;
#else
    unsigned char c;
    return read(0, &c, 1) == 1 ? (int)c : -1;
#endif
}

void term_wait_ms(unsigned ms) { mw_sleep_ms(ms); }

void term_put_line(int row, const char *text)
{
    if (row < 1 || row > MW_MAX_SCREEN_ROWS) return;
    if (strncmp(g_cache[row], text, LINE_CAP - 1) == 0 && strlen(text) < LINE_CAP) return;
    strncpy(g_cache[row], text, LINE_CAP - 1);
    g_cache[row][LINE_CAP - 1] = '\0';
    printf("\x1b[%d;1H%s\x1b[K", row, g_cache[row]);
}

void term_clear_below(int first_row)
{
    for (int r = first_row < 1 ? 1 : first_row; r <= MW_MAX_SCREEN_ROWS; r++)
        if (g_cache[r][0]) term_put_line(r, "");
}

void term_invalidate(void)
{
    memset(g_cache, 0, sizeof g_cache);
    fputs("\x1b[2J", stdout);
}

void term_flush(void) { fflush(stdout); }

int term_read_line(int row, const char *prompt, char *buf, size_t cap)
{
    buf[0] = '\0';
    if (!g_active) return fgets(buf, (int)cap, stdin) != NULL;
#ifndef _WIN32
    struct termios cooked = g_old_tio;
    tcsetattr(0, TCSANOW, &cooked);
#endif
    printf("\x1b[%d;1H\x1b[K%s\x1b[?25h", row, prompt);
    fflush(stdout);
    int ok = fgets(buf, (int)cap, stdin) != NULL;
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    fputs("\x1b[?25l", stdout);
    g_cache[row][0] = '\x01';                    /* force this line to be redrawn */
#ifndef _WIN32
    struct termios t = g_old_tio;
    t.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
#endif
    return ok;
}

void term_progress_bar(char *dst, size_t cap, double fraction, int width)
{
    if (fraction < 0) fraction = 0;
    if (fraction > 1) fraction = 1;
    int filled = (int)(fraction * width + 0.5);
    size_t o = 0;
    if (o + 1 < cap) dst[o++] = '[';
    for (int i = 0; i < width; i++) {
        const char *cell = i < filled ? "\xE2\x96\x88" : "\xE2\x96\x91";     /* █ / ░ */
        if (o + 4 >= cap) break;
        memcpy(dst + o, cell, 3); o += 3;
    }
    if (o + 2 < cap) dst[o++] = ']';
    dst[o] = '\0';
}
