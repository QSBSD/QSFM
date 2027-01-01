#include "ui/tabs.h"
#include "app.h"
#include "ui/gfx.h"
#include "ui/nav.h"
#include "ui/theme.h"
#include "util/path.h"
#include "util/utf8.h"
#include <stdio.h>
#include <string.h>

static int tab_w(void)
{
    int w = (g.W - SIDE_W - TABS_H) / (g.ntabs ? g.ntabs : 1), mx = sc(180);
    return w > mx ? mx : w < 1 ? 1 : w;
}

void tabs_init(void)
{
    g.ntabs = 1;
    g.tab = 0;
    snprintf(g.tabs[0].path, sizeof g.tabs[0].path, "%s", g.cwd);
}

static void save_current(void)
{
    snprintf(g.tabs[g.tab].path, sizeof g.tabs[0].path, "%s", g.cwd);
    g.tabs[g.tab].top = g.top;
}

static void load_current(void)
{
    char p[PATH_MAX], up[PATH_MAX];
    struct stat st;
    snprintf(p, sizeof p, "%s", g.tabs[g.tab].path);
    while (strcmp(p, "/") && (stat(p, &st) || !S_ISDIR(st.st_mode))) {
        path_parent(p, up, sizeof up);
        snprintf(p, sizeof p, "%s", up);
    }
    int top = g.tabs[g.tab].top;
    navigate(p);
    g.want_top = top;
    g.dirty = true;
}

void tab_new(const char *path, bool activate)
{
    if (g.ntabs >= MAX_TABS)
        return;
    save_current();
    snprintf(g.tabs[g.ntabs].path, sizeof g.tabs[0].path, "%s", path);
    g.tabs[g.ntabs].top = 0;
    g.ntabs++;
    if (activate) {
        g.tab = g.ntabs - 1;
        load_current();
    }
    g.dirty = true;
}

void tab_switch(int i)
{
    if (i < 0 || i >= g.ntabs || i == g.tab)
        return;
    save_current();
    g.tab = i;
    load_current();
}

/* closing the last tab does nothing */
void tab_close(int i)
{
    if (g.ntabs <= 1 || i < 0 || i >= g.ntabs)
        return;
    save_current();
    memmove(&g.tabs[i], &g.tabs[i + 1], (size_t)(g.ntabs - i - 1) * sizeof g.tabs[0]);
    g.ntabs--;
    g.dirty = true;
    if (i < g.tab) {
        g.tab--;
    } else if (i == g.tab) {
        if (g.tab >= g.ntabs)
            g.tab = g.ntabs - 1;
        load_current();
    }
}

int tab_at(int x)
{
    if (x < SIDE_W)
        return -1;
    int w = tab_w(), i = (x - SIDE_W) / w;
    if (i < g.ntabs)
        return i;
    return x - SIDE_W - g.ntabs * w < TABS_H ? g.ntabs : -1;
}

bool tab_close_hit(int i, int x)
{
    int w = tab_w();
    return g.ntabs > 1 && x >= SIDE_W + (i + 1) * w - TABS_H;
}

void tabs_draw(void)
{
    int y = TB_H, w = tab_w(), ty = y + (TABS_H - g.fh) / 2;
    gfx_fill(SIDE_W, y, g.W - SIDE_W, TABS_H, C_TB);
    gfx_fill(SIDE_W, y + TABS_H - 1, g.W - SIDE_W, 1, C_BORDER);
    for (int i = 0; i < g.ntabs; i++) {
        int x = SIDE_W + i * w;
        const char *path = i == g.tab ? g.cwd : g.tabs[i].path;
        const char *name = strcmp(path, "/") ? path_base(path) : "/";
        uint32_t bg = i == g.tab ? C_PLACE_SEL : C_TB;
        gfx_fill(x, y, w, TABS_H - 1, bg);
        gfx_fill(x + w - 1, y, 1, TABS_H - 1, C_BORDER);
        gfx_text(x + sc(8), ty, name, C_TEXT, bg, w - sc(12) - (g.ntabs > 1 ? TABS_H : 0));
        if (g.ntabs > 1)
            gfx_text(x + w - TABS_H + (TABS_H - g.cw) / 2, ty, "×", C_TEXT, bg, TABS_H);
    }
    gfx_text(SIDE_W + g.ntabs * w + (TABS_H - g.cw) / 2, ty, "+", C_TEXT, C_TB, TABS_H);
}
