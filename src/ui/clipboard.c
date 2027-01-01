#include "ui/clipboard.h"
#include "app.h"
#include "fs/selection.h"
#include "ui/dialog.h"
#include "ui/transfer.h"
#include "util/uri.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TI *paste_ti;
static char paste_dir[PATH_MAX];

static void clip_take(bool cut)
{
    int n;
    char **p = paths_selected(&n);
    if (!p)
        return;
    if (g.clip)
        paths_free(g.clip, g.nclip);
    g.clip = p;
    g.nclip = n;
    g.clip_cut = cut;
    g.clip_is_text = false;
    xcb_set_selection_owner(g.c, g.win, g.a_clipboard, XCB_CURRENT_TIME);
}

void clip_copy(void)
{
    clip_take(false);
}

void clip_cut(void)
{
    clip_take(true);
}

void clip_cut_done(void)
{
    if (!g.clip_cut)
        return;
    paths_free(g.clip, g.nclip);
    g.clip = NULL;
    g.nclip = 0;
    g.clip_cut = false;
}

void clip_copy_text(const char *text)
{
    char *t = strdup(text);
    if (!t)
        return;
    free(g.clip_text);
    g.clip_text = t;
    g.clip_is_text = true;
    xcb_set_selection_owner(g.c, g.win, g.a_clipboard, XCB_CURRENT_TIME);
}

static xcb_window_t clip_owner(void)
{
    xcb_get_selection_owner_reply_t *r =
        xcb_get_selection_owner_reply(g.c, xcb_get_selection_owner(g.c, g.a_clipboard), NULL);
    xcb_window_t w = r ? r->owner : XCB_NONE;
    free(r);
    return w;
}

static void request(xcb_atom_t target, xcb_atom_t prop)
{
    xcb_convert_selection(g.c, g.win, g.a_clipboard, target, prop, XCB_CURRENT_TIME);
}

void clip_request_text(TI *t)
{
    paste_ti = t;
    request(g.a_utf8, g.a_paste);
}

void clip_paste(void)
{
    snprintf(paste_dir, sizeof paste_dir, "%s", g.cwd);
    if (clip_owner() != g.win) { /* another window or program: ask it for the files */
        request(g.a_gnome, g.a_files);
        return;
    }
    if (g.clip_is_text || g.nclip == 0)
        return;
    int k;
    char **p = paths_dup(g.clip, g.nclip, &k);
    if (!p)
        return;
    transfer_begin(p, k, paste_dir, g.clip_cut, g.clip_cut, XCB_NONE);
}

char *clip_read_prop(xcb_atom_t prop, int *len)
{
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        g.c, xcb_get_property(g.c, 1, g.win, prop, XCB_GET_PROPERTY_TYPE_ANY, 0, 1u << 22), NULL);
    if (!r)
        return NULL;
    int n = xcb_get_property_value_length(r);
    char *s = malloc((size_t)n + 1);
    if (s) {
        memcpy(s, xcb_get_property_value(r), (size_t)n);
        s[n] = 0;
        *len = n;
    }
    free(r);
    return s;
}

char **uri_list_parse(const char *s, int *n)
{
    char **v = NULL;
    int cnt = 0;
    while (*s) {
        size_t l = strcspn(s, "\r\n");
        if (l > 7 && !strncmp(s, "file://", 7)) {
            const char *p = memchr(s + 7, '/', l - 7), *end = s + l; /* skips the host name */
            char out[PATH_MAX];
            size_t o = p ? uri_decode(p, (size_t)(end - p), out, sizeof out) : 0;
            while (o > 1 && out[o - 1] == '/')
                o--;
            out[o] = 0;
            if (o > 1) {
                if (!paths_push(&v, &cnt, out))
                    break;
            }
        }
        s += l;
        s += strspn(s, "\r\n");
    }
    *n = cnt;
    if (!cnt) {
        free(v);
        return NULL;
    }
    return v;
}

void clip_on_selnotify(xcb_selection_notify_event_t *e)
{
    if (e->selection != g.a_clipboard)
        return;
    int len = 0;
    if (e->property == XCB_NONE) {
        if (e->target == g.a_gnome)
            request(g.a_urilist, g.a_files);
        return;
    }
    char *s = clip_read_prop(e->property, &len);
    if (!s)
        return;
    if (e->property == g.a_paste) {
        if (paste_ti == &dlg.in && dlg.open) {
            ti_paste(paste_ti, s, len);
            dlg_draw();
        } else if (paste_ti == &g.path || paste_ti == &g.search) {
            ti_paste(paste_ti, s, len);
            g.dirty = true;
        }
    } else if (!dlg.open) {
        bool cut = e->target == g.a_gnome && !strncmp(s, "cut\n", 4);
        int n = 0;
        char **p = uri_list_parse(s, &n);
        if (p)
            transfer_begin(p, n, paste_dir, cut, false, XCB_NONE);
    }
    free(s);
}

char *uri_list_build(char *const *paths, int n, size_t *len)
{
    size_t cap = 16;
    for (int i = 0; i < n; i++)
        cap += strlen(paths[i]) * 3 + 16;
    char *s = malloc(cap);
    size_t o = 0;
    if (!s)
        return NULL;
    for (int i = 0; i < n; i++) {
        o += (size_t)sprintf(s + o, "file://");
        o += uri_encode(paths[i], s + o);
        s[o++] = '\r';
        s[o++] = '\n';
    }
    s[o] = 0;
    *len = o;
    return s;
}

static char *clip_build(xcb_atom_t target, size_t *len)
{
    if (target == g.a_urilist)
        return uri_list_build(g.clip, g.nclip, len);
    if (target == g.a_gnome) { /* "copy" or "cut", then one URI per line */
        size_t l = 0;
        char *u = uri_list_build(g.clip, g.nclip, &l), *s = u ? malloc(l + 8) : NULL;
        if (s) {
            size_t o = (size_t)sprintf(s, "%s", g.clip_cut ? "cut" : "copy");
            for (char *line = strtok(u, "\r\n"); line; line = strtok(NULL, "\r\n"))
                o += (size_t)sprintf(s + o, "\n%s", line);
            *len = o;
        }
        free(u);
        return s;
    }
    size_t cap = 1, o = 0;
    for (int i = 0; i < g.nclip; i++)
        cap += strlen(g.clip[i]) + 1;
    char *s = malloc(cap);
    for (int i = 0; s && i < g.nclip; i++)
        o += (size_t)sprintf(s + o, "%s\n", g.clip[i]);
    *len = o;
    return s;
}

void clip_on_selreq(xcb_selection_request_event_t *r)
{
    xcb_selection_notify_event_t n;
    memset(&n, 0, sizeof n);
    n.response_type = XCB_SELECTION_NOTIFY;
    n.requestor = r->requestor;
    n.selection = r->selection;
    n.target = r->target;
    n.time = r->time;
    n.property = XCB_ATOM_NONE;
    xcb_atom_t prop = r->property ? r->property : r->target;
    if (r->selection == g.a_clipboard && g.clip_is_text && g.clip_text) {
        if (r->target == g.a_targets) {
            xcb_atom_t t[3] = {g.a_targets, g.a_utf8, XCB_ATOM_STRING};
            xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, r->requestor, prop, XCB_ATOM_ATOM, 32, 3, t);
            n.property = prop;
        } else if (r->target == g.a_utf8 || r->target == XCB_ATOM_STRING) {
            xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, r->requestor, prop, r->target, 8,
                                (uint32_t)strlen(g.clip_text), g.clip_text);
            n.property = prop;
        }
    } else if (r->selection == g.a_clipboard && g.nclip > 0) {
        if (r->target == g.a_targets) {
            xcb_atom_t t[5] = {g.a_targets, g.a_urilist, g.a_gnome, g.a_utf8, XCB_ATOM_STRING};
            xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, r->requestor, prop, XCB_ATOM_ATOM, 32, 5, t);
            n.property = prop;
        } else if (r->target == g.a_urilist || r->target == g.a_gnome || r->target == g.a_utf8 ||
                   r->target == XCB_ATOM_STRING) {
            size_t len = 0;
            char *s = clip_build(r->target, &len);
            if (s) {
                xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, r->requestor, prop, r->target, 8, (uint32_t)len, s);
                free(s);
                n.property = prop;
            }
        }
    } else if (r->selection == g.a_xdndsel) {
        if (r->target == g.a_urilist && g.ndrag > 0) {
            size_t len = 0;
            char *s = uri_list_build(g.drag, g.ndrag, &len);
            if (s) {
                xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, r->requestor, prop, r->target, 8, (uint32_t)len, s);
                free(s);
                n.property = prop;
            }
        }
    }
    xcb_send_event(g.c, 0, r->requestor, XCB_EVENT_MASK_NO_EVENT, (const char *)&n);
    xcb_flush(g.c);
}
