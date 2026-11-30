/* SPDX-License-Identifier: GPL-2.0-or-later
 * libc-only launcher: block cancellation across exec/relocation/IFUNC. The
 * executable preinit gate installs handlers before unblocking these signals.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    /* Graphics-free query, before any limits or signal state are changed. */
    if (argc == 2 && !strcmp(argv[1], "--clock-ticks")) {
        long ticks = sysconf(_SC_CLK_TCK);
        if (ticks <= 0 || ticks > 100000) return 125;
        return printf("%ld\n", ticks) > 0 ? 0 : 125;
    }
    if (argc < 2 || argv[1][0] != '/' || geteuid() != 0) return 125;
    const char *text = getenv("ALVIDAA_DIRECTFB_GUARDIAN_PID");
    if (!text || !*text) return 125;
    for (const char *p = text; *p; ++p) if (*p < '0' || *p > '9') return 125;
    char *end;
    errno = 0;
    long parent = strtol(text, &end, 10);
    if (errno || *end || parent <= 1 || parent > INT_MAX || getppid() != parent) return 125;
    sigset_t signals;
    if (sigemptyset(&signals) || sigaddset(&signals, SIGTERM) || sigaddset(&signals, SIGINT) ||
        sigaddset(&signals, SIGHUP) || sigprocmask(SIG_BLOCK, &signals, NULL)) return 125;
    if (prctl(PR_SET_PDEATHSIG, (unsigned long)SIGTERM, 0UL, 0UL, 0UL) || getppid() != parent) return 125;
    struct rlimit core = {0, 0};
    struct rlimit files;
    if (getrlimit(RLIMIT_NOFILE, &files) || files.rlim_max < 64) return 125;
    if (files.rlim_max > 1024) files.rlim_max = 1024;
    files.rlim_cur = files.rlim_max;
    if (setrlimit(RLIMIT_CORE, &core) || setrlimit(RLIMIT_NOFILE, &files) ||
        setpriority(PRIO_PROCESS, 0, 10)) return 125;
    execv(argv[1], argv + 1);
    return 125; /* No graphics libraries loaded in this process on exec failure. */
}
