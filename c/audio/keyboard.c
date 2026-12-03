/* keyboard.c -- spacebar state.
 *
 * A terminal only reports key PRESSES (characters), never releases.  For a Morse
 * key we need both, so on Windows the physical key state is read directly with
 * GetAsyncKeyState.  On other systems (used only for development) the best a
 * terminal can do is a toggle: first press starts the beep, next press stops it.
 */
#include "keyboard.h"

#ifdef _WIN32
#  include <windows.h>
#  include <mmsystem.h>

static int g_timer_raised;

void mw_keyboard_init(void)
{
    if (!g_timer_raised) { timeBeginPeriod(1); g_timer_raised = 1; }     /* 1 ms sleeps */
}

void mw_keyboard_done(void)
{
    if (g_timer_raised) { timeEndPeriod(1); g_timer_raised = 0; }
}

int mw_keyboard_has_keyup(void) { return 1; }

int mw_space_state(int ch)
{
    (void)ch;
    /* In a classic console window, ignore the key while another window has focus. */
    HWND con = GetConsoleWindow();
    if (con && IsWindowVisible(con) && GetForegroundWindow() != con) return 0;
    return (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
}

#else

static int g_toggle;

void mw_keyboard_init(void) { g_toggle = 0; }
void mw_keyboard_done(void) {}
int  mw_keyboard_has_keyup(void) { return 0; }

int mw_space_state(int ch)
{
    if (ch == ' ') g_toggle = !g_toggle;
    return g_toggle;
}

#endif
