#include "app.h"
#include "config.h"
#include "x11.h"
#include "fs/places.h"
#include "ui/nav.h"
#include "ui/tabs.h"
#include "ui/ui.h"
#include "util/path.h"
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    g.argv0 = argv[0];
    signal(SIGPIPE, SIG_IGN);
    config_load();
    setlocale(LC_TIME, ""); /* month and weekday names in date_format */
    pthread_mutex_init(&g.mtx, NULL);
    if (x11_init())
        return 1;
    g.dr = g.back;
    g.anchor = -1;
    g.focus = F_LIST;
    g.show_hidden = cfg.show_hidden;

    ui_init();
    places_refresh();
    pthread_mutex_lock(&g.mtx);
    const char *home = getenv("HOME");
    char start[PATH_MAX];
    path_expand(cfg.start_dir, start, sizeof start);
    if (!start[0])
        snprintf(start, sizeof start, "%s", home && *home ? home : "/");
    if (argc > 1) /* folder to open */
        snprintf(start, sizeof start, "%s", argv[1]);
    navigate(start);
    if (!g.cwd[0])
        navigate(home && *home ? home : "/");
    if (!g.cwd[0])
        navigate("/");
    tabs_init();
    if (config_warnings()[0])
        err_msg(config_warnings());
    pthread_mutex_unlock(&g.mtx);

    xcb_map_window(g.c, g.win);
    xcb_flush(g.c);

    while (!g.quit) {
        xcb_generic_event_t *ev = xcb_wait_for_event(g.c);
        if (!ev)
            break;
        pthread_mutex_lock(&g.mtx);
        do {
            ui_event(ev);
            free(ev);
        } while (!g.quit && (ev = xcb_poll_for_event(g.c)));
        if (!g.quit)
            ui_after();
        pthread_mutex_unlock(&g.mtx);
        xcb_flush(g.c);
    }
    pthread_mutex_lock(&g.mtx);
    if (g.job)
        atomic_store(&g.job->cancel, true);
    pthread_mutex_unlock(&g.mtx);
    /* let a running copy or move finish: its thread dies with the process */
    xcb_unmap_window(g.c, g.win);
    xcb_flush(g.c);
    while (atomic_load(&g.busy))
        usleep(50000);
    xcb_disconnect(g.c);
    return 0;
}
