#include "fs/launch.h"
#include "app.h"
#include "config.h"
#include "util/path.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

/* runs "prog arg" detached (double fork), in dir unless it is NULL */
static void spawn(const char *dir, const char *prog, const char *arg)
{
    pid_t p = fork();
    if (p < 0) {
        err_set("fork", errno);
        return;
    }
    if (p == 0) {
        if (fork() != 0)
            _exit(0);
        setsid();
        signal(SIGPIPE, SIG_DFL); /* ignored signals are inherited across exec */
        int fd = open("/dev/null", O_RDWR);
        if (fd >= 0) {
            dup2(fd, 0);
            dup2(fd, 1);
            dup2(fd, 2);
            if (fd > 2)
                close(fd);
        }
        if (dir && chdir(dir))
            _exit(126);
        execlp(prog, prog, arg, (char *)NULL);
        _exit(127);
    }
    waitpid(p, NULL, 0);
}

void open_file(const char *path)
{
    spawn(NULL, cfg.opener, path);
}

/* runs: cfg.terminal <dir>, with dir as the working directory; main thread, g.mtx held */
void open_terminal(const char *dir)
{
    char prog[512];
    if (!cfg.terminal[0]) {
        err_msg("Не задан параметр terminal в config.conf (~/.config/QSFM/config.conf)");
        return;
    }
    path_expand(cfg.terminal, prog, sizeof prog);
    if (strchr(prog, '/') && access(prog, X_OK)) {
        err_set(prog, errno);
        return;
    }
    spawn(dir, prog, dir);
}

void open_window(const char *dir)
{
    spawn(NULL, g.argv0, dir);
}
