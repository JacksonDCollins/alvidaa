/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "loader_gate.h"
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

extern int alvidaa_loader_prepare_client(void) __attribute__((weak));

static volatile sig_atomic_t stop_requested;
static pid_t guardian;
static int authorized;
static int entered_main;

static void request_stop(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static int report(const char *message, size_t length)
{
    return write(3, message, length) == (ssize_t)length;
}

static int ipc_fd(int fd)
{
    struct stat st;
    return fstat(fd, &st) == 0 && (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode));
}

static pid_t guardian_pid(char **environment)
{
    const char prefix[] = "ALVIDAA_DIRECTFB_GUARDIAN_PID=";
    pid_t found = 0;
    for (char **entry = environment; entry && *entry; ++entry) {
        size_t i = 0;
        while (i < sizeof(prefix) - 1 && (*entry)[i] == prefix[i]) ++i;
        if (i != sizeof(prefix) - 1) continue;
        if (found) return 0;
        const char *text = *entry + i;
        unsigned value = 0;
        if (!*text) return 0;
        for (; *text; ++text) {
            if (*text < '0' || *text > '9' || value > (INT_MAX - (unsigned)(*text - '0')) / 10)
                return 0;
            value = value * 10 + (unsigned)(*text - '0');
        }
        if (value <= 1) return 0;
        found = (pid_t)value;
    }
    return found;
}

static void before_constructors(int argc, char **argv, char **environment)
{
    (void)argc;
    (void)argv;
    if (geteuid() != 0) _exit(125);
    sigset_t inherited, stops;
    if (sigprocmask(SIG_BLOCK, NULL, &inherited) || sigemptyset(&stops) ||
        sigaddset(&stops, SIGTERM) || sigaddset(&stops, SIGINT) || sigaddset(&stops, SIGHUP) ||
        sigismember(&inherited, SIGTERM) != 1 || sigismember(&inherited, SIGINT) != 1 ||
        sigismember(&inherited, SIGHUP) != 1) _exit(125);
    guardian = guardian_pid(environment);
    if (!guardian || getppid() != guardian || !ipc_fd(3) || !ipc_fd(4)) _exit(125);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = request_stop;
    if (sigemptyset(&action.sa_mask) || sigaction(SIGTERM, &action, NULL) ||
        sigaction(SIGINT, &action, NULL) || sigaction(SIGHUP, &action, NULL)) _exit(125);
    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, NULL) || prctl(PR_SET_PDEATHSIG, (unsigned long)SIGTERM, 0UL, 0UL, 0UL) ||
        getppid() != guardian) _exit(125);
    if (sigprocmask(SIG_UNBLOCK, &stops, NULL) || stop_requested) _exit(125);
    int flags = fcntl(3, F_GETFL);
    if (flags < 0 || fcntl(3, F_SETFL, flags | O_NONBLOCK) < 0) _exit(125);
    const char ready[] = "ALVIDAA_LOADER_BEFORE_CTORS\n";
    if (!report(ready, sizeof(ready) - 1)) _exit(125);
    struct pollfd permit = {.fd = 4, .events = POLLIN, .revents = 0};
    char byte = 0;
    if (poll(&permit, 1, 2000) != 1 || permit.revents != POLLIN ||
        read(4, &byte, 1) != 1 || byte != 'G' || stop_requested ||
        getppid() != guardian) _exit(125);
    if (alvidaa_loader_prepare_client && !alvidaa_loader_prepare_client()) _exit(125);
    authorized = 1;
    /* After this point, cancellation is deferred: never exit from a signal
     * handler while an unknown graphics constructor might hold shared locks. */
}

/* ELF executable preinit runs before DSO constructors. It does not precede
 * mapping/relocation/IFUNC code; independent supervision must start before exec. */
static void (*const preinit_entry)(int, char **, char **)
    __attribute__((section(".preinit_array"), used)) = before_constructors;

int alvidaa_loader_cancelled(void)
{
    return stop_requested || !authorized || getppid() != guardian;
}

int alvidaa_loader_enter_main(void)
{
    if (entered_main || !authorized) return 0;
    entered_main = 1;
    if (fcntl(3, F_SETFD, FD_CLOEXEC) < 0 || fcntl(4, F_SETFD, FD_CLOEXEC) < 0) return 0;
    const char complete[] = "ALVIDAA_LOADER_CTORS_DONE\n";
    return report(complete, sizeof(complete) - 1) && !alvidaa_loader_cancelled();
}
