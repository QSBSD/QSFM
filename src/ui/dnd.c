#include "ui/dnd.h"
#include "app.h"
#include "fs/selection.h"
#include "fs/trash.h"
#include "ui/clipboard.h"
#include "ui/dialog.h"
#include "ui/layout.h"
#include "ui/menu.h"
#include "ui/tabs.h"
#include "ui/theme.h"
#include "ui/transfer.h"
#include "util/path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/xcb_cursor.h>

#define XDND_VERSION 5

/* source side */
static bool dragging, status_wait, accepted, drop_wait, moved_again;
static xcb_window_t target;
static int last_x, last_y;
static unsigned last_state;
static xcb_timestamp_t last_time;
static xcb_cursor_t cur_yes, cur_no;

/* target side */
static xcb_window_t from;
static bool from_uris, drop_move;
static char drop_dir[PATH_MAX];

void dnd_init(void)
{
    uint32_t v = XDND_VERSION;
    xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, g.win, g.a_xdndaware, XCB_ATOM_ATOM, 32, 1, &v);
    xcb_cursor_context_t *cc = NULL;
    if (xcb_cursor_context_new(g.c, g.scr, &cc) == 0) {
        cur_yes = xcb_cursor_load_cursor(cc, "hand2");
        cur_no = xcb_cursor_load_cursor(cc, "X_cursor");
        xcb_cursor_context_free(cc);
    }
}

bool dnd_active(void)
{
    return dragging;
}

static void send(xcb_window_t to, xcb_atom_t type, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e)
{
    xcb_client_message_event_t ev;
    memset(&ev, 0, sizeof ev);
    ev.response_type = XCB_CLIENT_MESSAGE;
    ev.format = 32;
    ev.window = to;
    ev.type = type;
    ev.data.data32[0] = a;
    ev.data.data32[1] = b;
    ev.data.data32[2] = c;
    ev.data.data32[3] = d;
    ev.data.data32[4] = e;
    xcb_send_event(g.c, 0, to, XCB_EVENT_MASK_NO_EVENT, (const char *)&ev);
    xcb_flush(g.c);
}

static void set_cursor(bool ok)
{
    xcb_change_active_pointer_grab(g.c, ok ? cur_yes : cur_no, XCB_CURRENT_TIME,
                                   XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_BUTTON_1_MOTION);
}

/* ---- destination under a point of our window ---- */

static bool dest_at(int x, int y, char *out, size_t n, int *idx, int *place)
{
    *idx = *place = -1;
    if (x < 0 || y < 0 || x >= g.W || y >= g.H - ST_H || dlg.open || menu.open || atomic_load(&g.busy))
        return false;
    if (x < SIDE_W) {
        int i = layout_place_at(y);
        if (i < 0 || !g.places[i].mounted)
            return false;
        *place = i;
        snprintf(out, n, "%s", g.places[i].path);
        return true;
    }
    if (y < TB_H)
        return false;
    if (y < TB_H + TABS_H) {
        int t = tab_at(x);
        if (t < 0 || t >= g.ntabs)
            return false;
        snprintf(out, n, "%s", t == g.tab ? g.cwd : g.tabs[t].path);
        return true;
    }
    Layout l = layout_get();
    int i = layout_hit(&l, x, y);
    if (i >= 0 && g.v[i].is_dir && !(dragging && g.v[i].sel)) {
        *idx = i;
        return !path_join(out, n, g.cwd, g.v[i].name);
    }
    snprintf(out, n, "%s", g.cwd);
    return true;
}

static void highlight(int idx, int place)
{
    if (idx != g.drop_idx || place != g.drop_place) {
        g.drop_idx = idx;
        g.drop_place = place;
        g.dirty = true;
    }
}

/* ---- source ---- */

static bool is_aware(xcb_window_t w)
{
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g.c, xcb_get_property(g.c, 0, w, g.a_xdndaware, XCB_GET_PROPERTY_TYPE_ANY, 0, 1), NULL);
    bool yes = r && r->type != XCB_NONE;
    free(r);
    return yes;
}

/* the first XdndAware window on the way from the root down to the pointer */
static xcb_window_t find_target(int x, int y)
{
    xcb_window_t w = g.scr->root;
    for (int depth = 0; depth < 16; depth++) {
        xcb_translate_coordinates_reply_t *r = xcb_translate_coordinates_reply(
            g.c, xcb_translate_coordinates(g.c, g.scr->root, w, (int16_t)x, (int16_t)y), NULL);
        xcb_window_t child = r ? r->child : XCB_NONE;
        free(r);
        if (!child)
            break;
        w = child;
        if (is_aware(w))
            return w;
    }
    return XCB_NONE;
}

static void own_point(int rx, int ry, int *x, int *y)
{
    *x = *y = -1;
    xcb_translate_coordinates_reply_t *r = xcb_translate_coordinates_reply(
        g.c, xcb_translate_coordinates(g.c, g.scr->root, g.win, (int16_t)rx, (int16_t)ry), NULL);
    if (r) {
        *x = r->dst_x;
        *y = r->dst_y;
        free(r);
    }
}

static xcb_atom_t action(void)
{
    return last_state & XCB_MOD_MASK_CONTROL ? g.a_xdndcopy : g.a_xdndmove;
}

static void send_position(void)
{
    status_wait = true;
    moved_again = false;
    send(target, g.a_xdndposition, g.win, 0, (uint32_t)((last_x << 16) | (last_y & 0xffff)), last_time, action());
}

static void end_drag(void)
{
    dragging = drop_wait = false;
    xcb_ungrab_pointer(g.c, XCB_CURRENT_TIME);
    highlight(-1, -1);
    g.dirty = true;
}

void dnd_begin(void)
{
    if (g.drag)
        paths_free(g.drag, g.ndrag);
    g.drag = paths_selected(&g.ndrag);
    if (!g.drag)
        return;
    dragging = true;
    target = XCB_NONE;
    status_wait = accepted = drop_wait = moved_again = false;
    xcb_set_selection_owner(g.c, g.win, g.a_xdndsel, XCB_CURRENT_TIME);
    set_cursor(true);
    g.dirty = true;
}

void dnd_motion(int rx, int ry, unsigned state, xcb_timestamp_t time)
{
    if (!dragging || drop_wait)
        return;
    last_x = rx;
    last_y = ry;
    last_state = state;
    last_time = time;
    xcb_window_t w = find_target(rx, ry);
    if (w != target) {
        if (target && target != g.win)
            send(target, g.a_xdndleave, g.win, 0, 0, 0, 0);
        target = w;
        status_wait = accepted = false;
        highlight(-1, -1);
        if (w && w != g.win)
            send(w, g.a_xdndenter, g.win, (uint32_t)XDND_VERSION << 24, g.a_urilist, 0, 0);
    }
    if (target == g.win) {
        int x, y, idx, place;
        char dir[PATH_MAX];
        own_point(rx, ry, &x, &y);
        accepted = dest_at(x, y, dir, sizeof dir, &idx, &place);
        highlight(idx, place);
    } else if (target) {
        if (status_wait)
            moved_again = true;
        else
            send_position();
    }
    set_cursor(target && (accepted || status_wait));
}

static void do_drop(void)
{
    if (target && accepted) {
        send(target, g.a_xdnddrop, g.win, 0, last_time, 0, 0);
    } else if (target) {
        send(target, g.a_xdndleave, g.win, 0, 0, 0, 0);
    }
    end_drag();
}

void dnd_release(xcb_timestamp_t time)
{
    if (!dragging)
        return;
    last_time = time;
    if (target == g.win) {
        int x, y, idx, place, n;
        char dir[PATH_MAX];
        own_point(last_x, last_y, &x, &y);
        bool ok = dest_at(x, y, dir, sizeof dir, &idx, &place);
        bool move = action() == g.a_xdndmove;
        end_drag();
        if (!ok)
            return;
        char **p = paths_dup(g.drag, g.ndrag, &n);
        if (!p)
            return;
        /* dropped into the folder the files are already in: nothing to do */
        char par[PATH_MAX];
        path_parent(p[0], par, sizeof par);
        if (!strcmp(par, dir)) {
            paths_free(p, n);
            return;
        }
        if (!strcmp(dir, trash_files_dir()))
            start_trash(p, n);
        else
            transfer_begin(p, n, dir, move, false, XCB_NONE);
        return;
    }
    if (status_wait) {
        drop_wait = true; /* the drop follows the target's answer */
        xcb_ungrab_pointer(g.c, XCB_CURRENT_TIME);
        return;
    }
    do_drop();
}

void dnd_abort(void)
{
    if (!dragging)
        return;
    if (target && target != g.win)
        send(target, g.a_xdndleave, g.win, 0, 0, 0, 0);
    end_drag();
}

/* ---- target ---- */

void dnd_send_finished(xcb_window_t src, bool ok)
{
    if (src)
        send(src, g.a_xdndfinished, g.win, ok ? 1 : 0,
             ok ? (drop_move ? g.a_xdndmove : g.a_xdndcopy) : XCB_NONE, 0, 0);
}

static bool type_list_has_uris(xcb_window_t src)
{
    bool yes = false;
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g.c, xcb_get_property(g.c, 0, src, g.a_xdndtypes, XCB_ATOM_ATOM, 0, 1024), NULL);
    if (r) {
        const xcb_atom_t *a = xcb_get_property_value(r);
        for (int i = 0; i < xcb_get_property_value_length(r) / 4; i++)
            yes |= a[i] == g.a_urilist;
        free(r);
    }
    return yes;
}

bool dnd_client_message(xcb_client_message_event_t *e)
{
    const uint32_t *d = e->data.data32;
    if (e->type == g.a_xdndenter) {
        from = d[0];
        from_uris = (d[1] & 1) ? type_list_has_uris(from)
                               : d[2] == g.a_urilist || d[3] == g.a_urilist || d[4] == g.a_urilist;
    } else if (e->type == g.a_xdndposition) {
        int x, y, idx, place;
        own_point((int16_t)(d[2] >> 16), (int16_t)(d[2] & 0xffff), &x, &y);
        from = d[0];
        bool ok = from_uris && dest_at(x, y, drop_dir, sizeof drop_dir, &idx, &place);
        if (ok)
            drop_move = d[4] == g.a_xdndmove;
        highlight(ok ? idx : -1, ok ? place : -1);
        if (!ok)
            drop_dir[0] = 0;
        send(from, g.a_xdndstatus, g.win, ok ? 1 : 0, 0, 0, ok ? (drop_move ? g.a_xdndmove : g.a_xdndcopy) : XCB_NONE);
    } else if (e->type == g.a_xdndleave) {
        highlight(-1, -1);
        drop_dir[0] = 0;
    } else if (e->type == g.a_xdnddrop) {
        from = d[0];
        highlight(-1, -1);
        if (drop_dir[0])
            xcb_convert_selection(g.c, g.win, g.a_xdndsel, g.a_urilist, g.a_dndfile, d[2]);
        else
            dnd_send_finished(from, false);
    } else if (e->type == g.a_xdndstatus) {
        if (dragging && d[0] == target) {
            status_wait = false;
            accepted = d[1] & 1;
            if (drop_wait) {
                do_drop();
            } else {
                set_cursor(accepted);
                if (moved_again)
                    send_position();
            }
        }
    } else if (e->type == g.a_xdndfinished) {
        atomic_store(&g.reload, 1);
    } else {
        return false;
    }
    return true;
}

bool dnd_selection_notify(xcb_selection_notify_event_t *e)
{
    if (e->selection != g.a_xdndsel)
        return false;
    int len = 0, n = 0;
    char *s = e->property ? clip_read_prop(e->property, &len) : NULL;
    char **p = s ? uri_list_parse(s, &n) : NULL;
    free(s);
    if (!p || !drop_dir[0] || dlg.open) {
        if (p)
            paths_free(p, n);
        dnd_send_finished(from, false);
        return true;
    }
    if (!strcmp(drop_dir, trash_files_dir())) {
        start_trash(p, n);
        dnd_send_finished(from, true);
    } else {
        transfer_begin(p, n, drop_dir, drop_move, false, from);
    }
    return true;
}
