#include "fs/listing.h"
#include "app.h"
#include "util/path.h"
#include "util/utf8.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void list_clear(void)
{
    for (size_t i = 0; i < g.n; i++)
        free(g.v[i].name);
    g.n = 0;
    if (g.cap > 8192) {
        free(g.v);
        g.v = NULL;
        g.cap = 0;
    }
}

static int cmp_entry(const void *a, const void *b)
{
    const Entry *x = a, *y = b;
    if (x->is_dir != y->is_dir)
        return x->is_dir ? -1 : 1;
    return u8_casecmp(x->name, y->name);
}

static void *load_thread(void *arg)
{
    Job *j = arg;
    Entry *v = NULL;
    size_t n = 0, cap = 0;
    DIR *d = opendir(j->path);
    if (!d) {
        post_err(j->path, errno);
    } else {
        struct dirent *de;
        while (!atomic_load(&j->cancel) && (de = readdir(d))) {
            const char *nm = de->d_name;
            if (is_dot(nm) || (nm[0] == '.' && !j->hidden))
                continue;
            if (j->pat[0] && !u8_contains_ci(nm, j->pat))
                continue;
            if (n == cap) {
                size_t nc = cap ? cap * 2 : 1024;
                Entry *nv = realloc(v, nc * sizeof *nv);
                if (!nv) {
                    post_err(j->path, ENOMEM);
                    break;
                }
                v = nv;
                cap = nc;
            }
            Entry e;
            memset(&e, 0, sizeof e);
            struct stat st;
            if (fstatat(dirfd(d), nm, &st, AT_SYMLINK_NOFOLLOW) == 0) {
                if (S_ISLNK(st.st_mode)) {
                    struct stat s2;
                    if (fstatat(dirfd(d), nm, &s2, 0) == 0)
                        e.is_dir = S_ISDIR(s2.st_mode);
                } else {
                    e.is_dir = S_ISDIR(st.st_mode);
                }
                e.size = st.st_size;
                e.mtime = st.st_mtime;
                e.mode = st.st_mode;
            }
            e.name = strdup(nm);
            if (e.name)
                v[n++] = e;
        }
        closedir(d);
    }
    if (n && !atomic_load(&j->cancel))
        qsort(v, n, sizeof *v, cmp_entry);
    pthread_mutex_lock(&g.mtx);
    if (!atomic_load(&j->cancel)) {
        /* the list was emptied by start_load */
        free(g.v);
        g.v = v;
        g.n = n;
        g.cap = cap;
        v = NULL;
        n = 0;
        g.loading = false;
    }
    if (g.job == j)
        g.job = NULL;
    pthread_mutex_unlock(&g.mtx);
    for (size_t i = 0; i < n; i++)
        free(v[i].name);
    free(v);
    free(j);
    wake();
    return NULL;
}

/* main thread only, g.mtx held */
void start_load(const char *path, const char *pat)
{
    if (g.job)
        atomic_store(&g.job->cancel, true);
    list_clear();
    g.top = 0;
    g.anchor = -1;
    Job *j = calloc(1, sizeof *j);
    if (!j) {
        g.loading = false;
        err_set("calloc", ENOMEM);
        return;
    }
    atomic_init(&j->cancel, false);
    j->hidden = g.show_hidden;
    snprintf(j->path, sizeof j->path, "%s", path);
    snprintf(j->pat, sizeof j->pat, "%s", pat ? pat : "");
    g.job = j;
    g.loading = true;
    g.searching = j->pat[0] != 0;
    pthread_t t;
    int r = pthread_create(&t, NULL, load_thread, j);
    if (r) {
        g.job = NULL;
        g.loading = false;
        free(j);
        err_set("pthread_create", r);
    } else {
        pthread_detach(t);
    }
}
