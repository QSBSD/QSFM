#include "ui/ti_view.h"
#include "app.h"
#include "ui/font.h"
#include "ui/gfx.h"
#include "ui/theme.h"
#include "util/textinput.h"
#include "ui/clipboard.h"
#include <stdio.h>

void ti_draw(TI *t, int x, int y, int w, int h, bool focus, const char *hint)
{
    uint32_t all[1024];
    int n = gfx_u8_to_cp(t->buf, all, 1024);
    int pad = sc(4);
    int vis = (w - 2 * pad) / g.cw;
    int ci = ti_cur_index(t);
    int first = t->first;
    if (ci < first)
        first = ci;
    if (ci > first + vis - 1)
        first = ci - vis + 1;
    if (first < 0)
        first = 0;
    t->first = first;
    int ty = y + (h - g.fh) / 2;
    gfx_fill(x, y, w, h, C_BG);
    gfx_frame(x, y, w, h, focus ? C_FOCUS : C_BORDER);
    if (focus)
        gfx_frame(x + 1, y + 1, w - 2, h - 2, C_FOCUS);
    int cnt = n - first;
    if (cnt > vis)
        cnt = vis;
    if (cnt > 0) {
        font_draw(x + pad, ty, all + first, cnt, C_TEXT, C_BG);
        int a, b;
        if (focus && ti_sel_range(t, &a, &b)) {
            TI tmp = *t;
            tmp.cur = a;
            int ia = ti_cur_index(&tmp) - first;
            tmp.cur = b;
            int ib = ti_cur_index(&tmp) - first;
            if (ia < 0)
                ia = 0;
            if (ib > cnt)
                ib = cnt;
            if (ib > ia)
                font_draw(x + pad + ia * g.cw, ty, all + first + ia, ib - ia, C_SEL_TEXT, C_SEL);
        }
    } else if (!focus && n == 0 && hint)
        gfx_text(x + pad, ty, hint, C_DIM, C_BG, w - 2 * pad);
    if (focus)
        gfx_fill(x + pad + (ci - first) * g.cw, ty, met.line, g.fh, C_TEXT);
}

void ti_click(TI *t, int x, int mx, bool extend)
{
    int idx = t->first + (mx - x - sc(4) + g.cw / 2) / g.cw;
    if (idx < 0)
        idx = 0;
    t->cur = ti_index_to_byte(t, idx);
    if (!extend)
        t->sel = t->cur;
}

bool ti_shortcut(TI *t, uint32_t base)
{
    int a, b;
    switch (base) {
    case 'a':
        ti_select_all(t);
        return true;
    case 'c':
    case 'x':
        if (ti_sel_range(t, &a, &b)) {
            char tmp[sizeof t->buf];
            snprintf(tmp, sizeof tmp, "%.*s", b - a, t->buf + a);
            clip_copy_text(tmp);
            if (base == 'x')
                ti_delete_sel(t);
        }
        return true;
    case 'v':
        clip_request_text(t);
        return true;
    }
    return false;
}
