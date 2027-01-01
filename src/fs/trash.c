/* freedesktop.org trash: files/ holds the data, info/<name>.trashinfo the original path */
#include "fs/trash.h"
#include "app.h"
#include "config.h"
#include "fs/copy.h"
#include "fs/selection.h"
#include "util/path.h"
#include "util/uri.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

const char *trash_files_dir(void)
{
    static char p[PATH_MAX];
    snprintf(p, sizeof p, "%s/files", cfg.dir_trash);
    return p;
}

static void info_path(const char *name, char *out, size_t n)
{
    snprintf(out, n, "%s/info/%s.trashinfo", cfg.dir_trash, name);
}

static void mkdirs(const char *path)
{
    char p[PATH_MAX];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0700);
            *s = '/';
        }
    mkdir(p, 0700);
}

void trash_prepare(void)
{
    char p[PATH_MAX];
    mkdirs(trash_files_dir());
    snprintf(p, sizeof p, "%s/info", cfg.dir_trash);
    mkdirs(p);
}

bool in_trash(const char *path)
{
    const char *d = trash_files_dir();
    size_t l = strlen(d);
    return !strncmp(path, d, l) && path[l] == '/';
}

void trash_forget(const char *path)
{
    char par[PATH_MAX], info[PATH_MAX];
    path_parent(path, par, sizeof par);
    if (strcmp(par, trash_files_dir()))
        return;
    info_path(path_base(path), info, sizeof info);
    unlink(info);
}

void trash_purge_info(void)
{
    char dir[PATH_MAX], p[PATH_MAX];
    snprintf(dir, sizeof dir, "%s/info", cfg.dir_trash);
    DIR *d = opendir(dir);
    if (!d)
        return;
    struct dirent *de;
    while ((de = readdir(d))) {
        size_t l = strlen(de->d_name);
        if (l > 10 && !strcmp(de->d_name + l - 10, ".trashinfo") && !path_join(p, sizeof p, dir, de->d_name))
            unlink(p);
    }
    closedir(d);
}

static int trash_one(const char *src, Ctx *c)
{
    char info[PATH_MAX], dst[PATH_MAX], name[300];
    const char *base = path_base(src);
    size_t l = strlen(cfg.dir_trash), sl = strlen(src);
    /* neither the trash itself, nor anything in it, nor a folder that contains it */
    if ((!strncmp(src, cfg.dir_trash, l) && (src[l] == '/' || !src[l])) ||
        (!strncmp(cfg.dir_trash, src, sl) && cfg.dir_trash[sl] == '/')) {
        ctx_set(c, src, EINVAL);
        return -1;
    }
    if (sl >= PATH_MAX) {
        ctx_set(c, src, ENAMETOOLONG);
        return -1;
    }
    int fd = -1;
    struct stat st;
    for (int k = 1; k < 10000 && fd < 0; k++) {
        if (k == 1)
            snprintf(name, sizeof name, "%.200s", base);
        else
            snprintf(name, sizeof name, "%.200s.%d", base, k);
        if (path_join(dst, sizeof dst, trash_files_dir(), name) || !lstat(dst, &st))
            continue;
        info_path(name, info, sizeof info);
        fd = open(info, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0 && errno != EEXIST) {
            ctx_set(c, info, errno);
            return -1;
        }
    }
    if (fd < 0) {
        ctx_set(c, src, EEXIST);
        return -1;
    }
    FILE *f = fdopen(fd, "w");
    if (!f) {
        ctx_set(c, info, errno);
        close(fd);
        unlink(info);
        return -1;
    }
    char date[32];
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", &tm);
    fprintf(f, "[Trash Info]\nPath=");
    char enc[PATH_MAX * 3 + 1];
    uri_encode(src, enc);
    fputs(enc, f);
    fprintf(f, "\nDeletionDate=%s\n", date);
    if (fclose(f)) {
        ctx_set(c, info, errno);
        unlink(info);
        return -1;
    }
    if (fs_move(src, dst, c)) {
        int e = errno;
        if (!lstat(src, &st))
            unlink(info);
        errno = e;
        return -1;
    }
    return 0;
}

static int restore_one(const char *src, Ctx *c)
{
    char info[PATH_MAX], line[PATH_MAX * 3], orig[PATH_MAX] = "", dir[PATH_MAX], dst[PATH_MAX];
    struct stat st;
    info_path(path_base(src), info, sizeof info);
    FILE *f = fopen(info, "r");
    if (!f) {
        ctx_set(c, info, errno);
        return -1;
    }
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "Path=", 5))
            continue;
        uri_decode(line + 5, strcspn(line + 5, "\n"), orig, sizeof orig);
        break;
    }
    fclose(f);
    if (orig[0] != '/') {
        ctx_set(c, info, EINVAL);
        return -1;
    }
    path_parent(orig, dir, sizeof dir);
    mkdirs(dir);
    if (lstat(src, &st) || unique_dst(dir, path_base(orig), S_ISDIR(st.st_mode), dst, sizeof dst)) {
        ctx_set(c, orig, errno);
        return -1;
    }
    if (fs_move(src, dst, c))
        return -1;
    unlink(info);
    return 0;
}

typedef struct {
    char **paths;
    int n;
    bool restore;
} TrashJob;

static void *trash_thread(void *arg)
{
    TrashJob *j = arg;
    Ctx c;
    memset(&c, 0, sizeof c);
    c.buf = malloc(BUFSZ);
    if (!c.buf) {
        post_err("malloc", ENOMEM);
    } else {
        if (!j->restore)
            trash_prepare();
        for (int i = 0; i < j->n; i++) {
            if (j->restore ? restore_one(j->paths[i], &c) : trash_one(j->paths[i], &c)) {
                post_err(c.ctx, errno);
                break;
            }
        }
        free(c.buf);
    }
    paths_free(j->paths, j->n);
    free(j);
    op_end();
    return NULL;
}

static void run(char **paths, int n, bool restore)
{
    TrashJob *j = calloc(1, sizeof *j);
    if (j) {
        j->paths = paths;
        j->n = n;
        j->restore = restore;
        if (op_start(OP_TRASH, trash_thread, j))
            return;
    }
    free(j);
    paths_free(paths, n);
}

void start_trash(char **paths, int n)
{
    run(paths, n, false);
}

void start_restore(char **paths, int n)
{
    run(paths, n, true);
}
