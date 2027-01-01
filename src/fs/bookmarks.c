#include "fs/bookmarks.h"
#include "app.h"
#include "config.h"
#include "fs/selection.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool file_path(char *out, size_t n)
{
    char dir[600];
    if (!config_dir(dir, sizeof dir))
        return false;
    snprintf(out, n, "%s/bookmarks", dir);
    return true;
}

char **bookmarks_load(int *n)
{
    char path[700], line[PATH_MAX];
    char **v = NULL;
    *n = 0;
    FILE *f = file_path(path, sizeof path) ? fopen(path, "r") : NULL;
    if (!f)
        return NULL;
    while (*n < MAX_PLACES && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (line[0] != '/')
            continue;
        if (!paths_push(&v, n, line))
            break;
    }
    fclose(f);
    return v;
}

/* rewrites the list without "skip" and with "add" at the end */
static void save(const char *skip, const char *add)
{
    char path[700], tmp[720];
    int n;
    if (!file_path(path, sizeof path))
        return;
    char **v = bookmarks_load(&n);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        err_set(tmp, errno);
    for (int i = 0; i < n; i++) {
        if (f && (!skip || strcmp(v[i], skip)))
            fprintf(f, "%s\n", v[i]);
    }
    paths_free(v, n);
    if (!f)
        return;
    if (add)
        fprintf(f, "%s\n", add);
    if (fclose(f) || rename(tmp, path))
        err_set(path, errno);
    atomic_store(&g.places_dirty, 1);
}

bool bookmark_has(const char *path)
{
    int n;
    bool found = false;
    char **v = bookmarks_load(&n);
    for (int i = 0; i < n; i++)
        found |= !strcmp(v[i], path);
    paths_free(v, n);
    return found;
}

void bookmark_add(const char *path)
{
    if (!strchr(path, '\n') && !bookmark_has(path))
        save(NULL, path);
}

void bookmark_remove(const char *path)
{
    save(path, NULL);
}
