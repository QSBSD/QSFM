#include "util/textinput.h"
#include "util/utf8.h"
#include <X11/keysym.h>
#include <stdio.h>
#include <string.h>

void ti_set(TI *t, const char *s)
{
    snprintf(t->buf, sizeof t->buf, "%s", s);
    t->len = (int)strlen(t->buf);
    t->cur = t->sel = t->len;
    t->first = 0;
}

void ti_select_all(TI *t)
{
    t->sel = 0;
    t->cur = t->len;
}

bool ti_sel_range(const TI *t, int *a, int *b)
{
    *a = t->cur < t->sel ? t->cur : t->sel;
    *b = t->cur < t->sel ? t->sel : t->cur;
    return *a != *b;
}

void ti_delete_sel(TI *t)
{
    int a, b;
    if (!ti_sel_range(t, &a, &b))
        return;
    memmove(t->buf + a, t->buf + b, (size_t)(t->len - b + 1));
    t->len -= b - a;
    t->cur = t->sel = a;
}

static int prev_char(const TI *t, int pos)
{
    do
        pos--;
    while (pos > 0 && (t->buf[pos] & 0xC0) == 0x80);
    return pos;
}

static int next_char(const TI *t, int pos)
{
    do
        pos++;
    while (pos < t->len && (t->buf[pos] & 0xC0) == 0x80);
    return pos;
}

int ti_cur_index(const TI *t)
{
    int n = 0;
    for (int i = 0; i < t->cur; i++)
        if ((t->buf[i] & 0xC0) != 0x80)
            n++;
    return n;
}

int ti_index_to_byte(const TI *t, int idx)
{
    int pos = 0;
    while (idx > 0 && pos < t->len) {
        pos = next_char(t, pos);
        idx--;
    }
    return pos;
}

static void ti_insert(TI *t, uint32_t cp)
{
    char e[4];
    int n = u8_encode(cp, e);
    if (t->len + n >= (int)sizeof t->buf)
        return;
    memmove(t->buf + t->cur + n, t->buf + t->cur, (size_t)(t->len - t->cur + 1));
    memcpy(t->buf + t->cur, e, (size_t)n);
    t->cur += n;
    t->len += n;
}

void ti_paste(TI *t, const char *s, int n)
{
    ti_delete_sel(t);
    for (int i = 0; i < n && s[i];) {
        uint32_t cp;
        int k = u8_decode(s + i, &cp);
        if (k <= 0)
            break;
        if (cp >= 0x20 && cp != 0x7f)
            ti_insert(t, cp);
        i += k;
    }
    t->sel = t->cur;
}

int ti_key(TI *t, uint32_t ks, uint32_t cp, bool shift)
{
    int a, b;
    bool has = ti_sel_range(t, &a, &b);
    switch (ks) {
    case XK_BackSpace:
        if (has) {
            ti_delete_sel(t);
        } else if (t->cur > 0) {
            int p = prev_char(t, t->cur);
            memmove(t->buf + p, t->buf + t->cur, (size_t)(t->len - t->cur + 1));
            t->len -= t->cur - p;
            t->cur = t->sel = p;
        }
        return 1;
    case XK_Delete:
        if (has) {
            ti_delete_sel(t);
        } else if (t->cur < t->len) {
            int q = next_char(t, t->cur);
            memmove(t->buf + t->cur, t->buf + q, (size_t)(t->len - q + 1));
            t->len -= q - t->cur;
        }
        return 1;
    case XK_Left:
        if (has && !shift)
            t->cur = a;
        else if (t->cur > 0)
            t->cur = prev_char(t, t->cur);
        break;
    case XK_Right:
        if (has && !shift)
            t->cur = b;
        else if (t->cur < t->len)
            t->cur = next_char(t, t->cur);
        break;
    case XK_Home:
        t->cur = 0;
        break;
    case XK_End:
        t->cur = t->len;
        break;
    default:
        if (cp) {
            ti_delete_sel(t);
            ti_insert(t, cp);
            t->sel = t->cur;
            return 1;
        }
        return 0;
    }
    if (!shift)
        t->sel = t->cur;
    return 1;
}
