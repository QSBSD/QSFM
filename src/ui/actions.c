#include "ui/actions.h"
#include "app.h"
#include "fs/launch.h"
#include "fs/dirsize.h"
#include "config.h"
#include "fs/trash.h"
#include "fs/delete.h"
#include "ui/tabs.h"
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include "fs/selection.h"
#include "ui/dialog.h"
#include "ui/nav.h"
#include "util/fmt.h"
#include "util/path.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

void ask_delete(void)
{
    int n;
    char **p = paths_selected(&n);
    char msg[PATH_MAX + 128];
    if (!p)
        return;
    if (n == 1)
        snprintf(msg, sizeof msg, "Удалить безвозвратно «%s»?\nДействие необратимо.", path_base(p[0]));
    else
        snprintf(msg, sizeof msg, "Удалить безвозвратно выбранное (%d шт.)?\nДействие необратимо.", n);
    dlg_open(DK_CONFIRM, DA_DELETE, "Удаление", msg, NULL, NULL);
    dlg.paths = p;
    dlg.npaths = n;
}

void ask_rename(void)
{
    int n;
    char **p = paths_selected(&n);
    if (!p)
        return;
    if (n == 1)
        dlg_open(DK_INPUT, DA_RENAME, "Переименование", "Новое имя:", path_base(p[0]), p[0]);
    paths_free(p, n);
}

/* Delete key: to the trash; inside the trash there is nowhere to move to */
void ask_trash(void)
{
    int n;
    char **p = paths_selected(&n);
    if (!p)
        return;
    if (cfg.trash_hidden || in_trash(p[0])) { /* trash disabled: delete with confirmation */
        paths_free(p, n);
        ask_delete();
        return;
    }
    start_trash(p, n);
}

void restore_selected(void)
{
    int n;
    char **p = paths_selected(&n);
    if (p)
        start_restore(p, n);
}

void ask_empty_trash(void)
{
    DIR *d = opendir(trash_files_dir());
    char **p = NULL;
    int n = 0;
    struct dirent *de;
    while (d && (de = readdir(d))) {
        char full[PATH_MAX];
        if (is_dot(de->d_name) ||
            path_join(full, sizeof full, trash_files_dir(), de->d_name))
            continue;
        if (!paths_push(&p, &n, full))
            break;
    }
    if (d)
        closedir(d);
    if (!n) {
        free(p);
        trash_purge_info();
        return;
    }
    char msg[256];
    snprintf(msg, sizeof msg, "Очистить корзину (%d шт.)?\nДействие необратимо.", n);
    dlg_open(DK_CONFIRM, DA_DELETE, "Корзина", msg, NULL, NULL);
    dlg.paths = p;
    dlg.npaths = n;
}

void open_in_tab_selected(void)
{
    char full[PATH_MAX];
    if (selected_dir(full, sizeof full))
        tab_new(full, true);
}

static const char *type_name(mode_t m)
{
    if (S_ISDIR(m)) return "Каталог";
    if (S_ISREG(m)) return "Обычный файл";
    if (S_ISLNK(m)) return "Символьная ссылка";
    if (S_ISBLK(m)) return "Блочное устройство";
    if (S_ISCHR(m)) return "Символьное устройство";
    if (S_ISFIFO(m)) return "FIFO";
    if (S_ISSOCK(m)) return "Сокет";
    return "Неизвестно";
}

static void show_props(const char *path)
{
    struct stat st;
    if (lstat(path, &st)) {
        err_set(path, errno);
        return;
    }
    char sz[64], tm[192], sym[16], oct[8], dir[PATH_MAX], msg[PATH_MAX * 2 + 512];
    if (S_ISDIR(st.st_mode)) {
        snprintf(sz, sizeof sz, "вычисление…");
    } else {
        char h[32];
        human_size(st.st_size, h, sizeof h);
        snprintf(sz, sizeof sz, "%s (%lld байт)", h, (long long)st.st_size);
    }
    fmt_time(st.st_mtime, tm, sizeof tm);
    fmt_perms(st.st_mode, sym, oct, sizeof oct);
    path_parent(path, dir, sizeof dir);
    bool isdir = S_ISDIR(st.st_mode);
    snprintf(msg, sizeof msg, "Имя: %s\nТип: %s\nРазмер: %s%s\nИзменён: %s\nПрава: %s (%s)\nРасположение: %s",
             strcmp(path, "/") ? path_base(path) : "/", type_name(st.st_mode), sz,
             isdir ? "\nСодержит: …" : "", tm, sym, oct, dir);
    dlg_open(DK_PROPS, DA_NONE, "Свойства", msg, NULL, path);
    if (isdir)
        dirsize_start(path);
}

void ask_props(void)
{
    int n;
    char **p = paths_selected(&n);
    if (p && n == 1)
        show_props(p[0]);
    else
        show_props(g.cwd);
    if (p)
        paths_free(p, n);
}

void open_selected(void)
{
    int n = sel_count();
    for (size_t i = 0; i < g.n; i++) {
        char full[PATH_MAX];
        if (!g.v[i].sel || (g.v[i].is_dir && n != 1) || path_join(full, sizeof full, g.cwd, g.v[i].name))
            continue;
        if (g.v[i].is_dir) {
            navigate(full);
            return;
        }
        open_file(full);
    }
}

void open_terminal_selected(void)
{
    char full[PATH_MAX];
    if (selected_dir(full, sizeof full))
        open_terminal(full);
}
