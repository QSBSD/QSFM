#ifndef FM_WINPROPS_H
#define FM_WINPROPS_H

#include <stdbool.h>
#include <xcb/xcb.h>

/* properties window managers, wmctrl and xdotool rely on */
void win_set_props(xcb_window_t w, const char *title, bool dialog, int x, int y, int width, int height);
#endif
