#ifndef __LAUNCHERROR_H__
#define __LAUNCHERROR_H__

// The modal minui shows over its list when the last thing it launched exited
// with a code other than 0. fe.sh leaves LE_ERR_PATH (code, seconds, command)
// and LE_LOG_PATH (the program's last output, kept by ringlog.elf); A or B
// closes the modal, Y saves both to Profile/errorlogs on the SD. Files in /tmp
// are removed when it closes. An overlay of minui's main loop, like the Quick
// Menu: the list draws as usual, LE_draw goes on top. GFX_* only.

#include "api.h"

#define LE_ERR_PATH "/tmp/launch_error"
#define LE_LOG_PATH "/tmp/launch.log"

/**
 * @brief Opens the modal if fe.sh left an error from the last launch.
 *
 * Call once after GFX_init/PWR_init, before the main loop. With nothing to
 * show, removes whatever is left in /tmp and stays closed.
 * @param screen the GFX_init surface (for the layout).
 * @return 1 if the modal is open.
 */
int LE_open(SDL_Surface* screen);

/**
 * @brief Whether the modal is open.
 * @return 1 if it is.
 */
int LE_isOpen(void);

/**
 * @brief Handles this frame's input while open: A/B close, Y saves the log,
 *        the d-pad scrolls it.
 * @return 1 if the screen needs a redraw (closing included).
 */
int LE_input(void);

/**
 * @brief Draws the modal over what is on screen: dims it, then the panel.
 * @param screen the screen, the list already drawn on it.
 * @param show_setting brightness/volume being changed (PWR_update): its pill
 *        is drawn again over the dimming.
 */
void LE_draw(SDL_Surface* screen, int show_setting);

#endif
