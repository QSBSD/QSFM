#include "ui/transfer.h"
#include "app.h"
#include "fs/copy.h"
#include "fs/selection.h"
#include "ui/clipboard.h"
#include "ui/dialog.h"
#include "ui/dnd.h"
#include "util/path.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    bool active, move, cut;
    char **src;
    int n, i, nout;
    CopyItem *out;
    char dir[PATH_MAX];
    xcb_window_t dnd_src;
} t;

static void finish(void)
{
    paths_free(t.src, t.n);
    for (int i = 0; i < t.nout; i++) {
        free(t.out[i].src);
        free(t.out[i].dst);
    }
    free(t.out);
    t.active = false;
}

void transfer_cancel(void)
{
    if (!t.active)
        return;
    dnd_send_finished(t.dnd_src, false);
    finish();
}

static void add(const char *src, const char *dst, bool overwrite)
{
    CopyItem it = {strdup(src), strdup(dst), overwrite};
    if (it.src && it.dst) {
        t.out[t.nout++] = it;
    } else {
        free(it.src);
        free(it.dst);
    }
}

static bool inside(const char *path, const char *dir)
{
    size_t l = strlen(dir);
    return !strncmp(path, dir, l) && (path[l] == '/' || !path[l]);
}

/* the same folder, even if one of the paths goes through a symlink */
static bool same_dir(const char *a, const char *b)
{
    struct stat x, y;
    return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

/* dir is src or lies inside it once symlinks are resolved */
static bool into_itself(const char *src, const char *dir)
{
    char s[PATH_MAX], d[PATH_MAX];
    return realpath(src, s) && realpath(dir, d) && inside(d, s);
}

static void step(void)
{
    for (; t.i < t.n; t.i++) {
        const char *s = t.src[t.i];
        struct stat a, b;
        char to[PATH_MAX], par[PATH_MAX];
        if (lstat(s, &a)) {
            err_set(s, errno);
            transfer_cancel();
            return;
        }
        path_parent(s, par, sizeof par);
        if (t.move && same_dir(par, t.dir))
            continue; /* already here */
        if (S_ISDIR(a.st_mode) && into_itself(s, t.dir)) {
            err_msg(t.move ? "Нельзя переместить папку в саму себя" : "Нельзя копировать папку в саму себя");
            transfer_cancel();
            return;
        }
        if (path_join(to, sizeof to, t.dir, path_base(s))) {
            err_set(s, ENAMETOOLONG);
            transfer_cancel();
            return;
        }
        if (lstat(to, &b)) {
            add(s, to, false);
            continue;
        }
        /* overwriting is offered only when it cannot destroy the source or a folder */
        bool same = a.st_dev == b.st_dev && a.st_ino == b.st_ino;
        bool can = !same && S_ISDIR(a.st_mode) == S_ISDIR(b.st_mode) && !inside(s, to);
        char sug[PATH_MAX], msg[PATH_MAX + 128];
        if (unique_dst(t.dir, path_base(s), S_ISDIR(a.st_mode), sug, sizeof sug))
            snprintf(sug, sizeof sug, "%s", to);
        snprintf(msg, sizeof msg, "«%s» уже есть в папке назначения.%s\nНовое имя:", path_base(s),
                 can && S_ISDIR(a.st_mode) ? "\nПри перезаписи папки будут объединены." : "");
        dlg_open(DK_CONFLICT, DA_NONE, "Конфликт имён", msg, path_base(sug), s);
        dlg.can_overwrite = can;
        return;
    }
    if (t.nout) {
        CopyItem *out = t.out;
        int nout = t.nout;
        t.out = NULL;
        t.nout = 0;
        if (start_transfer(out, nout, t.move, t.dnd_src) && t.cut)
            clip_cut_done();
        finish();
    } else {
        transfer_cancel();
    }
}

void transfer_begin(char **src, int n, const char *dstdir, bool move, bool cut, xcb_window_t dnd_src)
{
    if (t.active || atomic_load(&g.busy)) {
        err_msg("Операция уже выполняется");
        dnd_send_finished(dnd_src, false);
        paths_free(src, n);
        return;
    }
    t.out = calloc((size_t)n, sizeof *t.out);
    if (!t.out) {
        dnd_send_finished(dnd_src, false);
        paths_free(src, n);
        return;
    }
    t.active = true;
    t.src = src;
    t.n = n;
    t.i = t.nout = 0;
    t.move = move;
    t.cut = cut;
    t.dnd_src = dnd_src;
    snprintf(t.dir, sizeof t.dir, "%s", dstdir);
    step();
}

void transfer_overwrite(void)
{
    char to[PATH_MAX];
    if (!t.active)
        return;
    if (!path_join(to, sizeof to, t.dir, path_base(t.src[t.i])))
        add(t.src[t.i], to, true);
    t.i++;
    step();
}

void transfer_rename(const char *name)
{
    char to[PATH_MAX];
    struct stat st;
    if (!t.active)
        return;
    if (!name[0] || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, "..") ||
        path_join(to, sizeof to, t.dir, name) || !lstat(to, &st)) {
        step(); /* unusable or taken: ask again */
        return;
    }
    add(t.src[t.i], to, false);
    t.i++;
    step();
}
