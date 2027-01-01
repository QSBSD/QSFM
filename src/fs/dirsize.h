#ifndef FM_DIRSIZE_H
#define FM_DIRSIZE_H

/* Folder size is counted in a background thread; the result arrives through dirsize_poll(). */
void dirsize_start(const char *path);
void dirsize_stop(void);
/* true once, when a result is ready */
int dirsize_poll(long long *bytes, long long *files, long long *dirs, int *incomplete);
#endif
