#ifndef FM_TI_VIEW_H
#define FM_TI_VIEW_H

#include <stdbool.h>
#include <stdint.h>
#include "util/textinput.h"

void ti_draw(TI *t, int x, int y, int w, int h, bool focus, const char *hint);
void ti_click(TI *t, int x, int mx, bool extend);
/* Ctrl+A/C/X/V inside a text field; true: the key was handled */
bool ti_shortcut(TI *t, uint32_t base);
#endif
