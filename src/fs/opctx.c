#include "fs/opctx.h"
#include <errno.h>
#include <stdio.h>
#include <time.h>

void ctx_tick(Ctx *c)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    long long ms = ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
    if (ms - c->last >= 80) {
        c->last = ms;
        wake();
    }
}

void ctx_set(Ctx *c, const char *p, int e)
{
    snprintf(c->ctx, sizeof c->ctx, "%s", p);
    errno = e;
}

bool op_start(int kind, void *(*fn)(void *), void *arg)
{
    if (atomic_load(&g.busy)) {
        err_msg("Операция уже выполняется");
        return false;
    }
    atomic_store(&g.opkind, kind);
    atomic_store(&g.done, 0);
    atomic_store(&g.total, 0);
    atomic_store(&g.busy, 1);
    pthread_t t;
    int r = pthread_create(&t, NULL, fn, arg);
    if (r) {
        atomic_store(&g.busy, 0);
        err_set("pthread_create", r);
        return false;
    }
    pthread_detach(t);
    return true;
}

void op_end(void)
{
    atomic_store(&g.busy, 0);
    atomic_store(&g.reload, 1);
    wake();
}
