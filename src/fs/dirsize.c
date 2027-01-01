#include "fs/dirsize.h"
#include "app.h"
#include "util/path.h"
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned gen;
    dev_t dev;
    long long bytes, files, dirs;
    int incomplete;
    char path[PATH_MAX];
} Size;

static atomic_uint cur_gen;
static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static Size result;
static int ready;

/* like du -x: symlinks are not followed, other file systems are not entered */
static void walk(Size *s, const char *path)
{
    DIR *d = opendir(path);
    if (!d) {
        s->incomplete = 1;
        return;
    }
    struct dirent *de;
    while (atomic_load(&cur_gen) == s->gen && (de = readdir(d))) {
        if (is_dot(de->d_name))
            continue;
        char sub[PATH_MAX];
        struct stat st;
        if (fstatat(dirfd(d), de->d_name, &st, AT_SYMLINK_NOFOLLOW)) {
            s->incomplete = 1;
        } else if (S_ISDIR(st.st_mode)) {
            s->dirs++;
            if (st.st_dev == s->dev) {
                if (path_join(sub, sizeof sub, path, de->d_name))
                    s->incomplete = 1;
                else
                    walk(s, sub);
            }
        } else {
            s->files++;
            if (S_ISREG(st.st_mode) || S_ISLNK(st.st_mode))
                s->bytes += st.st_size;
        }
    }
    closedir(d);
}

static void *size_thread(void *arg)
{
    Size *s = arg;
    struct stat st;
    if (!stat(s->path, &st)) {
        s->dev = st.st_dev;
        walk(s, s->path);
    } else {
        s->incomplete = 1;
    }
    pthread_mutex_lock(&mtx);
    bool current = atomic_load(&cur_gen) == s->gen;
    if (current) {
        result = *s;
        ready = 1;
    }
    pthread_mutex_unlock(&mtx);
    free(s);
    if (current)
        wake();
    return NULL;
}

void dirsize_stop(void)
{
    pthread_mutex_lock(&mtx);
    atomic_fetch_add(&cur_gen, 1);
    ready = 0;
    pthread_mutex_unlock(&mtx);
}

void dirsize_start(const char *path)
{
    dirsize_stop();
    Size *s = calloc(1, sizeof *s);
    if (!s)
        return;
    s->gen = atomic_load(&cur_gen);
    snprintf(s->path, sizeof s->path, "%s", path);
    pthread_t t;
    if (pthread_create(&t, NULL, size_thread, s))
        free(s);
    else
        pthread_detach(t);
}

int dirsize_poll(long long *bytes, long long *files, long long *dirs, int *incomplete)
{
    pthread_mutex_lock(&mtx);
    int r = ready;
    if (r) {
        *bytes = result.bytes;
        *files = result.files;
        *dirs = result.dirs;
        *incomplete = result.incomplete;
        ready = 0;
    }
    pthread_mutex_unlock(&mtx);
    return r;
}
