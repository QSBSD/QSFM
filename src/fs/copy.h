#ifndef FM_COPY_H
#define FM_COPY_H

#include <stdbool.h>
#include <stddef.h>
#include <xcb/xcb.h>
#include "fs/opctx.h"

#define BUFSZ (256 * 1024)

typedef struct {
    char *src, *dst; /* full paths */
    bool overwrite;
} CopyItem;

/* takes ownership of items; false: another operation is running */
bool start_transfer(CopyItem *items, int n, bool move, xcb_window_t dnd_src);
int unique_dst(const char *dir, const char *name, bool isdir, char *out, size_t n);
/* rename, or copy and delete across file systems; dst must not exist; c->buf needs BUFSZ bytes */
int fs_move(const char *src, const char *dst, Ctx *c);
#endif
