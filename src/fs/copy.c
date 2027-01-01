#define _GNU_SOURCE /* copy_file_range */
#include "fs/copy.h"
#include "app.h"
#include "fs/delete.h"
#include "fs/opctx.h"
#include "ui/dnd.h"
#include "util/path.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    CopyItem *it;
    int n;
    bool move;
    xcb_window_t dnd_src;
} CopyJob;

/* size of the regular files inside the folder */
static long long walk_dir(const char *path)
{
    DIR *d = opendir(path);
    if (!d)
        return 0;
    long long sum = 0;
    struct dirent *de;
    while ((de = readdir(d))) {
        struct stat st;
        char sub[PATH_MAX];
        if (is_dot(de->d_name) ||
            fstatat(dirfd(d), de->d_name, &st, AT_SYMLINK_NOFOLLOW))
            continue;
        if (S_ISREG(st.st_mode))
            sum += st.st_size;
        else if (S_ISDIR(st.st_mode) && !path_join(sub, sizeof sub, path, de->d_name))
            sum += walk_dir(sub);
    }
    closedir(d);
    return sum;
}

static long long walk_size(const char *path)
{
    struct stat st;
    if (lstat(path, &st))
        return 0;
    if (S_ISREG(st.st_mode))
        return st.st_size;
    return S_ISDIR(st.st_mode) ? walk_dir(path) : 0;
}

static int copy_file(const char *src, const char *dst, mode_t mode, Ctx *c)
{
    int e = 0;
    int in = open(src, O_RDONLY);
    if (in < 0) {
        ctx_set(c, src, errno);
        return -1;
    }
    int out = open(dst, O_WRONLY | O_CREAT | O_EXCL, mode & 0777);
    if (out < 0) {
        e = errno;
        close(in);
        ctx_set(c, dst, e);
        return -1;
    }
    /* reflink or in-kernel copy; the loop below finishes whatever is left */
    for (;;) {
        ssize_t r = copy_file_range(in, NULL, out, NULL, 4 << 20, 0);
        if (r <= 0)
            break;
        atomic_fetch_add(&g.done, r);
        ctx_tick(c);
    }
    for (;;) {
        ssize_t r = read(in, c->buf, BUFSZ);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            e = errno;
            ctx_set(c, src, e);
            goto fail;
        }
        if (r == 0)
            break;
        for (ssize_t off = 0; off < r;) {
            ssize_t w = write(out, c->buf + off, (size_t)(r - off));
            if (w < 0) {
                if (errno == EINTR)
                    continue;
                e = errno;
                ctx_set(c, dst, e);
                goto fail;
            }
            off += w;
        }
        atomic_fetch_add(&g.done, r);
        ctx_tick(c);
    }
    struct stat st;
    if (!fstat(in, &st)) { /* keep the permissions (despite umask) and the times */
        const struct timespec ts[2] = {st.st_atim, st.st_mtim};
        fchmod(out, st.st_mode & 0777);
        futimens(out, ts);
    }
    close(in);
    if (close(out)) {
        e = errno;
        unlink(dst);
        ctx_set(c, dst, e);
        return -1;
    }
    return 0;
fail:
    close(in);
    close(out);
    unlink(dst);
    errno = e;
    return -1;
}

static int copy_tree(const char *src, const char *dst, Ctx *c)
{
    struct stat st;
    if (lstat(src, &st)) {
        ctx_set(c, src, errno);
        return -1;
    }
    if (S_ISLNK(st.st_mode)) {
        char tgt[PATH_MAX];
        ssize_t n = readlink(src, tgt, sizeof tgt - 1);
        if (n < 0) {
            ctx_set(c, src, errno);
            return -1;
        }
        tgt[n] = 0;
        if (symlink(tgt, dst)) {
            ctx_set(c, dst, errno);
            return -1;
        }
        return 0;
    }
    if (S_ISREG(st.st_mode))
        return copy_file(src, dst, st.st_mode, c);
    if (S_ISFIFO(st.st_mode)) {
        if (mkfifo(dst, st.st_mode & 0777)) {
            ctx_set(c, dst, errno);
            return -1;
        }
        return 0;
    }
    if (!S_ISDIR(st.st_mode)) { /* sockets and devices: failing keeps a move from deleting them */
        ctx_set(c, src, ENOTSUP);
        return -1;
    }
    if (mkdir(dst, (st.st_mode & 0777) | 0700)) {
        ctx_set(c, dst, errno);
        return -1;
    }
    DIR *d = opendir(src);
    if (!d) {
        ctx_set(c, src, errno);
        return -1;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (is_dot(de->d_name))
            continue;
        char s2[PATH_MAX], d2[PATH_MAX];
        if (path_join(s2, sizeof s2, src, de->d_name) || path_join(d2, sizeof d2, dst, de->d_name)) {
            closedir(d);
            ctx_set(c, src, ENAMETOOLONG);
            return -1;
        }
        if (copy_tree(s2, d2, c)) {
            int e = errno;
            closedir(d);
            errno = e;
            return -1;
        }
    }
    closedir(d);
    chmod(dst, st.st_mode & 0777);
    const struct timespec ts[2] = {st.st_atim, st.st_mtim};
    utimensat(AT_FDCWD, dst, ts, 0);
    return 0;
}

/* name conflict: "name (копия).ext", "name (копия 2).ext", ... */
int unique_dst(const char *dir, const char *name, bool isdir, char *out, size_t n)
{
    struct stat st;
    if (path_join(out, n, dir, name))
        return -1;
    if (lstat(out, &st) != 0)
        return 0;
    char stem[512], ext[512];
    const char *dot = isdir ? NULL : strrchr(name, '.');
    if (dot && dot != name) {
        snprintf(stem, sizeof stem, "%.*s", (int)(dot - name), name);
        snprintf(ext, sizeof ext, "%s", dot);
    } else {
        snprintf(stem, sizeof stem, "%s", name);
        ext[0] = 0;
    }
    for (int k = 1; k < 10000; k++) {
        char cand[1100];
        if (k == 1)
            snprintf(cand, sizeof cand, "%s (копия)%s", stem, ext);
        else
            snprintf(cand, sizeof cand, "%s (копия %d)%s", stem, k, ext);
        if (path_join(out, n, dir, cand))
            return -1;
        if (lstat(out, &st) != 0)
            return 0;
    }
    errno = EEXIST;
    return -1;
}

int fs_move(const char *src, const char *dst, Ctx *c)
{
    if (rename(src, dst) == 0)
        return 0;
    if (errno != EXDEV) {
        ctx_set(c, src, errno);
        return -1;
    }
    if (copy_tree(src, dst, c))
        return -1;
    return rm_tree(src, c);
}

/* replaces the file dst with src atomically */
static int replace_file(const char *src, const char *dst, bool move, Ctx *c)
{
    if (move) {
        if (rename(src, dst) == 0)
            return 0;
        if (errno != EXDEV) {
            ctx_set(c, src, errno);
            return -1;
        }
    }
    char dir[PATH_MAX], tmp[PATH_MAX];
    path_parent(dst, dir, sizeof dir);
    int r = snprintf(tmp, sizeof tmp, "%s/.qsfm-%ld.tmp", dir, (long)getpid());
    if (r < 0 || (size_t)r >= sizeof tmp) {
        ctx_set(c, dst, ENAMETOOLONG);
        return -1;
    }
    unlink(tmp);
    if (copy_tree(src, tmp, c))
        return -1;
    if (rename(tmp, dst)) {
        int e = errno;
        unlink(tmp);
        ctx_set(c, dst, e);
        return -1;
    }
    if (move && unlink(src)) {
        ctx_set(c, src, errno);
        return -1;
    }
    return 0;
}

/* overwrite: folders are merged, files are replaced */
static int put_over(const char *src, const char *dst, bool move, Ctx *c)
{
    struct stat a, b;
    if (lstat(src, &a)) {
        ctx_set(c, src, errno);
        return -1;
    }
    if (lstat(dst, &b)) {
        if (move)
            return fs_move(src, dst, c);
        return copy_tree(src, dst, c);
    }
    if (a.st_dev == b.st_dev && a.st_ino == b.st_ino)
        return 0;
    if (S_ISDIR(a.st_mode) != S_ISDIR(b.st_mode)) {
        ctx_set(c, dst, S_ISDIR(b.st_mode) ? EISDIR : ENOTDIR);
        return -1;
    }
    if (!S_ISDIR(a.st_mode)) {
        if (!S_ISREG(a.st_mode) && !S_ISLNK(a.st_mode))
            return 0;
        return replace_file(src, dst, move, c);
    }
    DIR *d = opendir(src);
    if (!d) {
        ctx_set(c, src, errno);
        return -1;
    }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (is_dot(de->d_name))
            continue;
        char s2[PATH_MAX], d2[PATH_MAX];
        if (path_join(s2, sizeof s2, src, de->d_name) || path_join(d2, sizeof d2, dst, de->d_name)) {
            closedir(d);
            ctx_set(c, src, ENAMETOOLONG);
            return -1;
        }
        if (put_over(s2, d2, move, c)) {
            int e = errno;
            closedir(d);
            errno = e;
            return -1;
        }
    }
    closedir(d);
    if (move && rmdir(src) && errno != ENOTEMPTY) {
        ctx_set(c, src, errno);
        return -1;
    }
    return 0;
}

static void items_free(CopyItem *it, int n)
{
    for (int i = 0; i < n; i++) {
        free(it[i].src);
        free(it[i].dst);
    }
    free(it);
}

static void *copy_thread(void *arg)
{
    CopyJob *j = arg;
    Ctx c;
    memset(&c, 0, sizeof c);
    c.buf = malloc(BUFSZ);
    bool ok = c.buf != NULL;
    if (!c.buf) {
        post_err("malloc", ENOMEM);
    } else {
        long long total = 0;
        for (int i = 0; i < j->n; i++) {
            struct stat a, b;
            char dir[PATH_MAX];
            path_parent(j->it[i].dst, dir, sizeof dir);
            /* a move within one file system is a rename: nothing to count */
            if (j->move && !lstat(j->it[i].src, &a) && !stat(dir, &b) && a.st_dev == b.st_dev)
                continue;
            total += walk_size(j->it[i].src);
        }
        atomic_store(&g.total, total);
        wake();
        for (int i = 0; i < j->n && ok; i++) {
            const char *src = j->it[i].src, *to = j->it[i].dst;
            struct stat st;
            char dir[PATH_MAX], dst[PATH_MAX];
            if (lstat(src, &st)) {
                post_err(src, errno);
                ok = false;
                break;
            }
            int r;
            if (j->it[i].overwrite) {
                r = put_over(src, to, j->move, &c);
            } else {
                /* the name may have been taken meanwhile */
                path_parent(to, dir, sizeof dir);
                if (unique_dst(dir, path_base(to), S_ISDIR(st.st_mode), dst, sizeof dst)) {
                    post_err(to, errno);
                    ok = false;
                    break;
                }
                r = j->move ? fs_move(src, dst, &c) : copy_tree(src, dst, &c);
            }
            if (r) {
                post_err(c.ctx, errno);
                ok = false;
            }
        }
        free(c.buf);
    }
    items_free(j->it, j->n);
    dnd_send_finished(j->dnd_src, ok);
    free(j);
    op_end();
    return NULL;
}

/* main thread, g.mtx held; takes ownership of items */
bool start_transfer(CopyItem *items, int n, bool move, xcb_window_t dnd_src)
{
    CopyJob *j = calloc(1, sizeof *j);
    if (j) {
        j->it = items;
        j->n = n;
        j->move = move;
        j->dnd_src = dnd_src;
        if (op_start(OP_COPY, copy_thread, j))
            return true;
    }
    free(j);
    items_free(items, n);
    dnd_send_finished(dnd_src, false);
    return false;
}
