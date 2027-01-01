#include "ui/keyboard.h"
#include "app.h"
#include "fs/copy.h"
#include "fs/listing.h"
#include "fs/selection.h"
#include "ui/actions.h"
#include "ui/clipboard.h"
#include "ui/dialog.h"
#include "ui/dnd.h"
#include "ui/tabs.h"
#include "ui/ti_view.h"
#include "fs/bookmarks.h"
#include "fs/launch.h"
#include "ui/layout.h"
#include "ui/menu.h"
#include "ui/nav.h"
#include "util/keysym.h"
#include "util/path.h"
#include "util/textinput.h"
#include "util/utf8.h"
#include <X11/keysym.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void key_syms(xcb_key_press_event_t *e, uint32_t *ks, uint32_t *cp, uint32_t *base)
{
    int shift = (e->state & XCB_MOD_MASK_SHIFT) ? 1 : 0;
    int grp = (e->state >> 13) & 3;
    uint32_t k0 = xcb_key_symbols_get_keysym(g.syms, e->detail, grp * 2);
    uint32_t k1 = xcb_key_symbols_get_keysym(g.syms, e->detail, grp * 2 + 1);
    if (!k0 && grp) {
        k0 = xcb_key_symbols_get_keysym(g.syms, e->detail, 0);
        k1 = xcb_key_symbols_get_keysym(g.syms, e->detail, 1);
    }
    if (!k1)
        k1 = k0;
    if (e->state & XCB_MOD_MASK_LOCK) {
        uint32_t c0 = ks_to_cp(k0), c1 = ks_to_cp(k1);
        if (cp_fold(c0) != c0 || cp_fold(c1) != c1)
            shift ^= 1;
    }
    if (k0 >= XK_KP_Space && k0 <= XK_KP_Equal && (e->state & XCB_MOD_MASK_2))
        shift ^= 1;
    *ks = shift ? k1 : k0;
    *cp = ks_to_cp(*ks);
    *base = xcb_key_symbols_get_keysym(g.syms, e->detail, 0);
}

static void select_only(int idx)
{
    clear_sel();
    if (idx >= 0 && idx < (int)g.n) {
        g.v[idx].sel = true;
        g.anchor = idx;
        Layout l = layout_get();
        int row = idx / l.cols;
        if (row < g.top)
            g.top = row;
        else if (row >= g.top + l.vis)
            g.top = row - l.vis + 1;
        layout_clamp_top(&l);
    }
}

static void list_key(uint32_t ks, unsigned state)
{
    Layout l = layout_get();
    int cur = g.anchor;
    for (size_t i = 0; i < g.n && cur < 0; i++)
        if (g.v[i].sel)
            cur = (int)i;
    int n = (int)g.n;
    switch (ks) {
    case XK_Delete:
        if (state & XCB_MOD_MASK_SHIFT)
            ask_delete();
        else
            ask_trash();
        break;
    case XK_F2: ask_rename(); break;
    case XK_F5: reload_dir(); break;
    case XK_BackSpace: nav_up(); break;
    case XK_Return: open_selected(); break;
    case XK_Escape: clear_sel(); break;
    case XK_Left: if (n) select_only(cur < 0 ? 0 : (cur > 0 ? cur - 1 : 0)); break;
    case XK_Right: if (n) select_only(cur < 0 ? 0 : (cur < n - 1 ? cur + 1 : n - 1)); break;
    case XK_Up: if (n) select_only(cur < 0 ? n - 1 : (cur >= l.cols ? cur - l.cols : cur)); break;
    case XK_Down:
        if (n)
            select_only(cur < 0 ? 0 : (cur + l.cols < n ? cur + l.cols : (cur / l.cols < (n - 1) / l.cols ? n - 1 : cur)));
        break;
    case XK_Page_Up: if (n) select_only(cur - l.vis * l.cols < 0 ? 0 : cur - l.vis * l.cols); break;
    case XK_Page_Down: if (n) select_only(cur + l.vis * l.cols >= n ? n - 1 : cur + l.vis * l.cols); break;
    case XK_Home: if (n) select_only(0); break;
    case XK_End: if (n) select_only(n - 1); break;
    }
}

void kb_on_key(xcb_key_press_event_t *e)
{
    uint32_t ks, cp, base;
    key_syms(e, &ks, &cp, &base);
    bool ctrl = (e->state & XCB_MOD_MASK_CONTROL) != 0;
    if (ks == XK_KP_Enter)
        ks = XK_Return;
    if (ctrl)
        cp = 0;
    if (ks == XK_ISO_Left_Tab) /* Shift+Tab */
        ks = XK_Tab;
    if (dnd_active()) {
        if (ks == XK_Escape)
            dnd_abort();
        return;
    }
    if (dlg.open) {
        dlg_key(ks, cp, base, e->state);
        return;
    }
    if (menu.open) {
        if (ks == XK_Escape)
            menu_close();
        return;
    }
    g.dirty = true;
    if (ctrl) {
        if (ks == XK_Tab) { /* Ctrl+Tab, Ctrl+Shift+Tab */
            tab_switch((g.tab + ((e->state & XCB_MOD_MASK_SHIFT) ? g.ntabs - 1 : 1)) % g.ntabs);
            return;
        }
        if (g.focus != F_LIST && ti_shortcut(g.focus == F_PATH ? &g.path : &g.search, base))
            return;
        switch (base) {
        case 't':
            tab_new(g.cwd, true);
            return;
        case 'w':
            tab_close(g.tab);
            return;
        case 'n':
            open_window(g.cwd);
            return;
        case 'd':
            bookmark_add(g.cwd);
            return;
        case 'l':
            g.focus = F_PATH;
            ti_select_all(&g.path);
            return;
        case 'f':
            g.focus = F_SEARCH;
            ti_select_all(&g.search);
            return;
        case 'h':
            g.show_hidden = !g.show_hidden;
            reload_dir();
            return;
        case 'c':
            if (g.focus == F_LIST) clip_copy();
            return;
        case 'x':
            if (g.focus == F_LIST) clip_cut();
            return;
        case 'v':
            if (g.focus == F_LIST) clip_paste();
            return;
        case 'a':
            if (g.focus == F_LIST)
                for (size_t i = 0; i < g.n; i++)
                    g.v[i].sel = true;
            return;
        }
        if (g.focus == F_LIST)
            return;
    }
    if (g.focus == F_PATH) {
        if (ks == XK_Return) {
            char p[PATH_MAX];
            path_expand(g.path.buf, p, sizeof p);
            g.focus = F_LIST;
            navigate(p);
            ti_set(&g.path, g.cwd);
        } else if (ks == XK_Escape) {
            ti_set(&g.path, g.cwd);
            g.focus = F_LIST;
        } else {
            ti_key(&g.path, ks, cp, e->state & XCB_MOD_MASK_SHIFT);
        }
    } else if (g.focus == F_SEARCH) {
        if (ks == XK_Return) {
            if (g.search.len == 0)
                reload_dir();
            else
                start_load(g.cwd, g.search.buf);
        } else if (ks == XK_Escape) {
            ti_set(&g.search, "");
            g.focus = F_LIST;
            if (g.searching)
                reload_dir();
        } else {
            ti_key(&g.search, ks, cp, e->state & XCB_MOD_MASK_SHIFT);
        }
    } else {
        list_key(ks, e->state);
    }
}
