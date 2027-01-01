#ifndef FM_X11_H
#define FM_X11_H

#include <xcb/xcb.h>

int x11_init(void);
xcb_atom_t x11_atom(const char *name);
#endif
