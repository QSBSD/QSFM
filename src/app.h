#ifndef FM_APP_H
#define FM_APP_H

#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <xcb/xcb.h>
#include <xcb/xcb_keysyms.h>
#include "util/textinput.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#define MAX_PLACES 96
#define MAX_TABS 16

enum { F_LIST, F_PATH, F_SEARCH };
enum { OP_NONE, OP_COPY, OP_DELETE, OP_MOUNT, OP_TRASH };
enum { PL_HOME, PL_DESK, PL_MOUNT, PL_DOWNLOADS, PL_PICTURES, PL_MUSIC, PL_VIDEOS, PL_TRASH, PL_BOOKMARK };

typedef struct {
    char *name;
    off_t size;
    time_t mtime;
    mode_t mode;
    bool is_dir, sel;
} Entry;

typedef struct {
    char label[64];
    char path[512];
    int kind; /* PL_* */
    bool mounted;
} Place;

typedef struct Job {
    atomic_bool cancel;
    bool hidden;
    char path[PATH_MAX];
    char pat[256];
} Job;

typedef struct {
    xcb_connection_t *c;
    xcb_screen_t *scr;
    xcb_window_t win;
    xcb_pixmap_t back;
    xcb_gcontext_t gc;
    xcb_drawable_t dr;
    xcb_cursor_t cursor;
    xcb_key_symbols_t *syms;
    uint8_t depth;
    int W, H, cw, fh, asc;
    xcb_atom_t a_protocols, a_delete, a_clipboard, a_targets, a_urilist, a_utf8, a_wake, a_netwmname,
        a_paste, a_files, a_gnome, a_dndfile;
    xcb_atom_t a_xdndaware, a_xdndenter, a_xdndposition, a_xdndstatus, a_xdndleave, a_xdnddrop, a_xdndfinished,
        a_xdndsel, a_xdndtypes, a_xdndcopy, a_xdndmove;
    const char *argv0;

    pthread_mutex_t mtx;
    Entry *v;
    size_t n, cap;
    bool loading, searching;
    Job *job;
    char cwd[PATH_MAX];
    long long space_free, space_total; /* of the file system holding cwd; total == 0: unknown */
    int top, anchor, focus;
    TI path, search;
    bool show_hidden;
    Place places[MAX_PLACES];
    int nplaces;

    char *clip_text; /* plain text put on the clipboard (path from the properties dialog) */
    bool clip_is_text;
    char **clip;
    int nclip;
    bool clip_cut;

    atomic_int busy, opkind, reload, places_dirty;
    atomic_llong done, total;
    char nav_path[512];
    char err[512];
    bool has_err;

    struct {
        char path[PATH_MAX];
        int top;
    } tabs[MAX_TABS];
    int ntabs, tab;
    int want_top; /* scroll position to restore once the folder is loaded, -1: none */
    int side_top; /* first visible row of the side panel */

    char **drag; /* files being dragged out of this window */
    int ndrag;
    int drop_idx; /* folder under a drag, highlighted; -1: none */
    int drop_place;

    TI *ti_drag; /* text field in which the mouse selects */
    xcb_timestamp_t ti_click_time;

    bool quit, dirty, drag_sb;
    int drag_off;

    /* rubber-band selection: pending = button 1 pressed in the list, on = the pointer moved far enough */
    bool band_pend, band_on, band_add;
    int band_ax, band_ay, band_cx, band_cy; /* anchor and pointer in list content coordinates */
    int band_px, band_py, band_idx;         /* press position (window) and the entry under it */
    unsigned band_state;
    bool *band_base;                        /* selection before the drag (add mode) */
    int band_n0;
} App;

extern App g;

void wake(void);
void err_msg(const char *m);
void err_set(const char *ctx, int e);
void post_err(const char *ctx, int e);
void post_msg(const char *m);
#endif
