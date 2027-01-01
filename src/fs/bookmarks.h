#ifndef FM_BOOKMARKS_H
#define FM_BOOKMARKS_H

#include <stdbool.h>

/* one folder per line in <config dir>/bookmarks */
char **bookmarks_load(int *n);
bool bookmark_has(const char *path);
void bookmark_add(const char *path);
void bookmark_remove(const char *path);
#endif
