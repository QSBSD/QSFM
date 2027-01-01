#include "ui/dialog.h"
#include "fs/delete.h"
#include "fs/selection.h"
#include "fs/dirsize.h"
#include "ui/transfer.h"
#include "ui/winprops.h"
#include "util/fmt.h"
#include "ui/clipboard.h"
#include "ui/gfx.h"
#include "ui/nav.h"
#include "ui/theme.h"
#include "ui/ti_view.h"
#include "util/path.h"
#include "util/utf8.h"
#include <X11/keysym.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

Dlg dlg;

static int imax(int a, int b)
{
    return a > b ? a : b;
}

static int dlg_lh(void)
{
    return imax(sc(18), g.fh + sc(5));
}

static int dlg_th(void)
{
    return imax(sc(23), g.fh + sc(8));
}

static int dlg_text_y(void)
{
    return dlg_th() + sc(13);
}

enum { B_OK, B_CANCEL, B_COPYPATH, B_OVERWRITE, B_RENAME };

/* fills the buttons of the dialog, returns their number */
static int dlg_buttons(int id[3], const char *lb[3])
{
    int n = 0;
#define ADD(i, l) (id[n] = (i), lb[n] = (l), n++)
    switch (dlg.kind) {
    case DK_MSG:
        ADD(B_OK, "OK");
        break;
    case DK_CONFIRM:
        ADD(B_OK, "Да");
        ADD(B_CANCEL, "Нет");
        break;
    case DK_PROPS:
        ADD(B_COPYPATH, dlg.copied ? "Скопировано" : "Копировать путь");
        ADD(B_CANCEL, "OK");
        break;
    case DK_CONFLICT:
        if (dlg.can_overwrite)
            ADD(B_OVERWRITE, "Перезаписать");
        ADD(B_RENAME, "Переименовать");
        ADD(B_CANCEL, "Отмена");
        break;
    default:
        ADD(B_OK, "OK");
        ADD(B_CANCEL, "Отмена");
    }
#undef ADD
    return n;
}

static int dlg_btn_w(void)
{
    int id[3];
    const char *lb[3];
    int n = u8_len("Отмена");
    for (int i = 0, k = dlg_buttons(id, lb); i < k; i++)
        n = imax(n, u8_len(lb[i]));
    if (dlg.kind == DK_PROPS)
        n = imax(n, u8_len("Копировать путь"));
    return imax(sc(90), n * g.cw + sc(dlg.kind == DK_CONFLICT ? 20 : 30));
}

static bool dlg_has_input(void)
{
    return dlg.kind == DK_INPUT || dlg.kind == DK_CONFLICT;
}

static void dlg_wrap(const char *msg)
{
    int maxc = (dlg.w - 2 * sc(16)) / g.cw;
    if (maxc > 58)
        maxc = 58;
    const char *p = msg;
    dlg.nl = 0;
    while (*p && dlg.nl < 14) {
        char *o = dlg.lines[dlg.nl];
        size_t bytes = 0;
        int cnt = 0;
        while (*p && *p != '\n' && cnt < maxc) {
            uint32_t cp;
            int k = u8_decode(p, &cp);
            memcpy(o + bytes, p, (size_t)k);
            bytes += (size_t)k;
            p += k;
            cnt++;
        }
        o[bytes] = 0;
        dlg.nl++;
        if (*p == '\n')
            p++;
    }
}

static int dlg_input_y(void)
{
    return dlg_text_y() + dlg.nl * dlg_lh() + sc(6);
}

static void dlg_btn(int i, int *x, int *y, int *w, int *h)
{
    int id[3];
    const char *lb[3];
    int nb = dlg_buttons(id, lb), gap = sc(10);
    *w = dlg_btn_w();
    *h = FLD_H;
    *y = dlg.h - FLD_H - sc(12);
    *x = (dlg.w - nb * *w - (nb - 1) * gap) / 2 + i * (*w + gap);
}

void dlg_draw(void)
{
    xcb_drawable_t save = g.dr;
    g.dr = dlg.win;
    int m = sc(16);
    gfx_fill(0, 0, dlg.w, dlg.h, C_SIDE);
    gfx_frame(0, 0, dlg.w, dlg.h, C_BORDER);
    gfx_fill(1, 1, dlg.w - 2, dlg_th(), C_SEL);
    gfx_text(sc(10), 1 + (dlg_th() - g.fh) / 2, dlg.title, C_SEL_TEXT, C_SEL, dlg.w - 2 * sc(10));
    for (int i = 0; i < dlg.nl; i++)
        gfx_text(m, dlg_text_y() + i * dlg_lh(), dlg.lines[i], C_TEXT, C_SIDE, dlg.w - 2 * m);
    if (dlg_has_input())
        ti_draw(&dlg.in, m, dlg_input_y(), dlg.w - 2 * m, FLD_H, true, NULL);
    int id[3];
    const char *lb[3];
    for (int i = 0, k = dlg_buttons(id, lb); i < k; i++) {
        int x, y, w, h;
        dlg_btn(i, &x, &y, &w, &h);
        gfx_fill(x, y, w, h, C_BTN);
        gfx_frame(x, y, w, h, C_BORDER);
        int tw = u8_len(lb[i]) * g.cw;
        gfx_text(x + (w - tw) / 2, y + (h - g.fh) / 2, lb[i], C_TEXT, C_BTN, w);
    }
    g.dr = save;
}

void dlg_open(int kind, int action, const char *title, const char *msg, const char *init, const char *arg)
{
    memset(&dlg, 0, sizeof dlg);
    dlg.kind = kind;
    dlg.action = action;
    dlg.w = imax(sc(440), 58 * g.cw + 2 * sc(16));
    if (dlg.w > g.scr->width_in_pixels)
        dlg.w = g.scr->width_in_pixels;
    snprintf(dlg.title, sizeof dlg.title, "%s", title);
    if (arg)
        snprintf(dlg.arg, sizeof dlg.arg, "%s", arg);
    dlg_wrap(msg);
    dlg.h = dlg_text_y() + dlg.nl * dlg_lh() + (dlg_has_input() ? FLD_H + sc(12) : sc(6)) + FLD_H + sc(24);
    if (dlg_has_input()) {
        ti_set(&dlg.in, init ? init : "");
        ti_select_all(&dlg.in);
    }
    int x = (g.W - dlg.w) / 2, y = (g.H - dlg.h) / 3;
    xcb_translate_coordinates_reply_t *r =
        xcb_translate_coordinates_reply(g.c, xcb_translate_coordinates(g.c, g.win, g.scr->root, 0, 0), NULL);
    if (r) {
        x += r->dst_x;
        y += r->dst_y;
        free(r);
    }
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    /* an ordinary (managed) window: wmctrl and xdotool can see and close it */
    dlg.win = gfx_create_win(x, y, dlg.w, dlg.h, false,
                             XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_BUTTON_PRESS |
                                 XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_BUTTON_1_MOTION |
                                 XCB_EVENT_MASK_STRUCTURE_NOTIFY);
    win_set_props(dlg.win, dlg.title, true, x, y, dlg.w, dlg.h);
    xcb_map_window(g.c, dlg.win);
    dlg.open = true;
}

static void dlg_close(void)
{
    if (!dlg.open)
        return;
    if (dlg.kind == DK_PROPS)
        dirsize_stop();
    if (g.ti_drag == &dlg.in)
        g.ti_drag = NULL;
    xcb_destroy_window(g.c, dlg.win);
    if (dlg.paths)
        paths_free(dlg.paths, dlg.npaths);
    dlg.paths = NULL;
    dlg.open = false;
    g.dirty = true;
}

void dlg_dismiss(void)
{
    bool conflict = dlg.open && dlg.kind == DK_CONFLICT;
    dlg_close();
    if (conflict)
        transfer_cancel();
}

void dlg_size_ready(void)
{
    long long b, f, d;
    int inc;
    if (!dirsize_poll(&b, &f, &d, &inc) || !dlg.open || dlg.kind != DK_PROPS)
        return;
    for (int i = 0; i < dlg.nl; i++) {
        if (strncmp(dlg.lines[i], "Размер:", strlen("Размер:")))
            continue;
        char h[32];
        human_size(b, h, sizeof h);
        snprintf(dlg.lines[i], sizeof dlg.lines[i], "Размер: %s%s (%lld байт)", inc ? "не менее " : "", h, b);
        if (i + 1 < dlg.nl && !strncmp(dlg.lines[i + 1], "Содержит:", strlen("Содержит:")))
            snprintf(dlg.lines[i + 1], sizeof dlg.lines[0], "Содержит: файлов %lld, папок %lld", f, d);
        dlg_draw();
        break;
    }
}

static void dlg_ok(void)
{
    int action = dlg.action;
    char name[1024], arg[PATH_MAX];
    snprintf(name, sizeof name, "%s", dlg.in.buf);
    snprintf(arg, sizeof arg, "%s", dlg.arg);
    char **paths = dlg.paths;
    int np = dlg.npaths;
    dlg.paths = NULL;
    dlg.npaths = 0;
    dlg_close();
    if (action == DA_DELETE) {
        if (paths)
            start_delete(paths, np);
        return;
    }
    if (action != DA_RENAME && action != DA_NEWDIR && action != DA_NEWFILE)
        return;
    if (!name[0] || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, "..")) {
        err_set(name, EINVAL);
        return;
    }
    char dir[PATH_MAX], to[PATH_MAX];
    struct stat st;
    if (action == DA_RENAME)
        path_parent(arg, dir, sizeof dir);
    else
        snprintf(dir, sizeof dir, "%s", g.cwd);
    if (path_join(to, sizeof to, dir, name)) {
        err_set(name, ENAMETOOLONG);
        return;
    }
    if (action == DA_RENAME) {
        if (strcmp(arg, to) == 0)
            return;
        if (lstat(to, &st) == 0) {
            err_set(to, EEXIST);
            return;
        }
        if (rename(arg, to)) {
            err_set(arg, errno);
            return;
        }
    } else if (action == DA_NEWDIR) {
        if (mkdir(to, 0755)) {
            err_set(to, errno);
            return;
        }
    } else {
        int fd = open(to, O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (fd < 0) {
            err_set(to, errno);
            return;
        }
        close(fd);
    }
    reload_dir();
}

static void dlg_press_button(int id)
{
    char name[1024];
    switch (id) {
    case B_COPYPATH:
        clip_copy_text(dlg.arg);
        dlg.copied = true;
        dlg_draw();
        break;
    case B_OVERWRITE:
        dlg_close();
        transfer_overwrite();
        break;
    case B_RENAME:
        snprintf(name, sizeof name, "%s", dlg.in.buf);
        dlg_close();
        transfer_rename(name);
        break;
    case B_OK:
        dlg_ok();
        break;
    default:
        dlg_dismiss();
    }
}

void dlg_key(uint32_t ks, uint32_t cp, uint32_t base, unsigned state)
{
    if (ks == XK_Return) {
        /* Enter never overwrites */
        dlg_press_button(dlg.kind == DK_CONFLICT ? B_RENAME : B_OK);
        return;
    }
    if (ks == XK_Escape) {
        dlg_dismiss();
        return;
    }
    if (state & XCB_MOD_MASK_CONTROL) {
        if (dlg_has_input() && ti_shortcut(&dlg.in, base))
            dlg_draw();
        else if (dlg.kind == DK_PROPS && base == 'c')
            dlg_press_button(B_COPYPATH);
        return;
    }
    if (dlg_has_input() && ti_key(&dlg.in, ks, cp, state & XCB_MOD_MASK_SHIFT))
        dlg_draw();
}

void dlg_press(xcb_button_press_event_t *e)
{
    if (e->detail != 1)
        return;
    int id[3];
    const char *lb[3];
    for (int i = 0, k = dlg_buttons(id, lb); i < k; i++) {
        int x, y, w, h;
        dlg_btn(i, &x, &y, &w, &h);
        if (e->event_x >= x && e->event_x < x + w && e->event_y >= y && e->event_y < y + h) {
            dlg_press_button(id[i]);
            return;
        }
    }
    int iy = dlg_input_y();
    if (dlg_has_input() && e->event_y >= iy && e->event_y < iy + FLD_H) {
        if (e->time - g.ti_click_time < 400) {
            ti_select_all(&dlg.in);
        } else {
            ti_click(&dlg.in, sc(16), e->event_x, e->state & XCB_MOD_MASK_SHIFT);
            g.ti_drag = &dlg.in;
        }
        g.ti_click_time = e->time;
        dlg_draw();
    }
}

void dlg_motion(int x)
{
    ti_click(&dlg.in, sc(16), x, true);
    dlg_draw();
}
