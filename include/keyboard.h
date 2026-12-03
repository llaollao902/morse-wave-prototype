/* keyboard.h -- spacebar state for live keying. */
#ifndef MW_KEYBOARD_H
#define MW_KEYBOARD_H

/* Call once before polling (raises the timer resolution on Windows). */
void mw_keyboard_init(void);
void mw_keyboard_done(void);

/* 1 if this platform can see the key being RELEASED, so the beep lasts exactly
 * as long as the key is held (Windows). Elsewhere the spacebar toggles the beep. */
int  mw_keyboard_has_keyup(void);

/* Returns the current state of the spacebar (1 = down).  `ch` is the character
 * just read from the terminal (or -1); only the toggle fallback uses it. */
int  mw_space_state(int ch);

#endif
