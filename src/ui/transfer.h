#ifndef FM_TRANSFER_H
#define FM_TRANSFER_H

#include <stdbool.h>
#include <xcb/xcb.h>

/* Copies or moves src[] into dstdir, asking about every name conflict first.
 * Takes ownership of src. cut: the sources come from our own "cut" clipboard.
 * dnd_src: window to send XdndFinished to when done, or XCB_NONE. */
void transfer_begin(char **src, int n, const char *dstdir, bool move, bool cut, xcb_window_t dnd_src);
void transfer_overwrite(void);
void transfer_rename(const char *name);
void transfer_cancel(void);
#endif
