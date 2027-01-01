#ifndef FM_TABS_H
#define FM_TABS_H

#include <stdbool.h>

void tabs_init(void);
void tab_new(const char *path, bool activate);
void tab_switch(int i);
void tab_close(int i);
void tabs_draw(void);
/* index of the tab under x; g.ntabs: the "+" button; -1: nothing */
int tab_at(int x);
bool tab_close_hit(int i, int x);
#endif
