#include "fs/selection.h"
#include "app.h"
#include "util/path.h"
#include <stdlib.h>
#include <string.h>

char **paths_selected(int *cnt)
{
    int c = 0;
    for (size_t i = 0; i < g.n; i++)
        if (g.v[i].sel)
            c++;
    *cnt = 0;
    if (!c)
        return NULL;
    char **p = calloc((size_t)c, sizeof *p);
    if (!p)
        return NULL;
    int k = 0;
    for (size_t i = 0; i < g.n; i++) {
        if (!g.v[i].sel)
            continue;
        char full[PATH_MAX];
        if (path_join(full, sizeof full, g.cwd, g.v[i].name))
            continue;
        p[k] = strdup(full);
        if (p[k])
            k++;
    }
    *cnt = k;
    return p;
}

void paths_free(char **p, int n)
{
    for (int i = 0; i < n; i++)
        free(p[i]);
    free(p);
}

bool paths_push(char ***v, int *n, const char *s)
{
    char **nv = realloc(*v, (size_t)(*n + 1) * sizeof *nv);
    if (!nv)
        return false;
    *v = nv;
    if (!(nv[*n] = strdup(s)))
        return false;
    (*n)++;
    return true;
}

char **paths_dup(char *const *src, int n, int *cnt)
{
    char **p = NULL;
    *cnt = 0;
    for (int i = 0; i < n; i++)
        if (!paths_push(&p, cnt, src[i])) {
            paths_free(p, *cnt);
            *cnt = 0;
            return NULL;
        }
    return p;
}

int sel_count(void)
{
    int c = 0;
    for (size_t i = 0; i < g.n; i++)
        c += g.v[i].sel;
    return c;
}

void clear_sel(void)
{
    for (size_t i = 0; i < g.n; i++)
        g.v[i].sel = false;
}

bool selected_is_dir(void)
{
    const Entry *one = NULL;
    for (size_t i = 0; i < g.n; i++) {
        if (!g.v[i].sel)
            continue;
        if (one)
            return false;
        one = &g.v[i];
    }
    return one && one->is_dir;
}

bool selected_dir(char *out, size_t n)
{
    for (size_t i = 0; i < g.n; i++)
        if (g.v[i].sel && g.v[i].is_dir)
            return !path_join(out, n, g.cwd, g.v[i].name);
    return false;
}
