#define _POSIX_C_SOURCE 200809L
#include "native-probe.h"
#include <stddef.h>

int alvidaa_native_probe(const struct probe_api *api, enum probe_mode mode,
                        probe_reporter report, int (*cancelled)(void))
{
    IDirectFB *dfb = NULL;
    DFBResult result = DFB_OK;
    char name[] = "alvidaa-directfb-probe";
    char *arguments[] = {name, NULL};
    char **argv = arguments;
    int argc = 1;
    const struct { const char *name; const char *value; } options[] = {
        {"session", "0"}, {"force-slave", NULL},
        {"no-init-layer", NULL}, {"no-sighandler", NULL},
    };
    if (mode != PROBE_ATTACH_ONLY && mode != PROBE_INVISIBLE_WINDOW && mode != PROBE_COLOUR_WINDOW && mode != PROBE_DISPLAY_EGL)
        return 1;
    if (mode == PROBE_COLOUR_WINDOW && !api->wait_ms) return 1;
    if (mode == PROBE_DISPLAY_EGL && !api->egl_display) return 1;
    if (cancelled()) goto cancel;
    report(PROBE_VERSION, DFB_OK, mode);
    if (api->check_version(1, 4, 2) != NULL) {
        result = DFB_FAILURE;
        report(PROBE_VERSION, result, mode);
        goto finish;
    }
    report(PROBE_INIT, DFB_OK, mode);
    result = api->init(&argc, &argv);
    report(PROBE_INIT, result, mode);
    if (result != DFB_OK) goto finish;
    for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); ++i) {
        if (cancelled()) goto cancel;
        result = api->set_option(options[i].name, options[i].value);
        report(PROBE_OPTIONS, result, mode);
        if (result != DFB_OK) goto finish;
    }
    if (cancelled()) goto cancel;
    report(PROBE_ATTACH, DFB_OK, mode);
    result = api->create(&dfb);
    report(PROBE_ATTACH, result, mode);
    /* A failed factory output is not an owned, usable interface. */
    if (result != DFB_OK) { dfb = NULL; goto finish; }
    if (!dfb) { result = DFB_FAILURE; report(PROBE_ATTACH, result, mode); goto finish; }
    if (cancelled()) goto cancel;
    if (mode == PROBE_INVISIBLE_WINDOW) {
        report(PROBE_WINDOW, DFB_OK, mode);
        result = alvidaa_probe_invisible_window(dfb, DLID_PRIMARY);
        report(PROBE_WINDOW, result, mode);
    }
    if (mode == PROBE_COLOUR_WINDOW) {
        report(PROBE_WINDOW, DFB_OK, mode);
        result = alvidaa_probe_colour_window(dfb, COLOUR_LAYER, report, cancelled, api->wait_ms);
        report(PROBE_WINDOW, result, mode);
    }
    if (mode == PROBE_DISPLAY_EGL) result = api->egl_display(dfb, report, cancelled);
    if (cancelled() && result == DFB_OK) goto cancel;
    goto finish;

cancel:
    result = DFB_FAILURE;
    report(PROBE_CANCELLED, result, mode);
finish:
    if (dfb) {
        DFBResult released = dfb->Release(dfb);
        report(PROBE_RELEASE, released, mode);
        if (result == DFB_OK) result = released;
    }
    report(result == DFB_OK ? PROBE_COMPLETE : PROBE_FAILED, result, mode);
    return result == DFB_OK ? 0 : 1;
}

#ifndef ALVIDAA_NATIVE_TEST
#ifdef ALVIDAA_EGL_QUERY
#include "egl-query.h"
#include "egl-display.h"
#endif
#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <gnu/libc-version.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static void request_stop(int signal_number) { (void)signal_number; stopping = 1; }
static int cancelled(void) { return stopping != 0; }
static int wait_ms(unsigned int milliseconds)
{
    struct timespec remaining = {milliseconds / 1000, (long)(milliseconds % 1000) * 1000000L};
    while (!stopping && nanosleep(&remaining, &remaining) != 0) {
        if (errno != EINTR) return -1;
    }
    return stopping ? -1 : 0;
}

static void report_record(uint32_t magic, int32_t kind, int32_t value, enum probe_mode mode)
{
    const struct { uint32_t magic; int32_t kind; int32_t value; int32_t mode; } record = {
        magic, kind, value, mode
    };
    static_assert(sizeof(record) == 16, "fixed diagnostic packet");
    const unsigned char *data = (const unsigned char *)&record;
    size_t remaining = sizeof(record);
    while (remaining) {
        ssize_t written = write(3, data, remaining);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) { stopping = 1; return; }
        remaining -= (size_t)written;
        data += written;
    }
}

static void report_status(enum probe_stage stage, DFBResult result, enum probe_mode mode)
{
    report_record(0x414c5644, stage, (int32_t)result, mode);
}
#ifdef ALVIDAA_EGL_QUERY
static void report_info(enum probe_info key, unsigned int value, enum probe_mode mode)
{
    report_record(0x414c5649, key, (int32_t)value, mode);
}
static DFBResult display_probe(IDirectFB *dfb, probe_reporter report, int (*stop)(void))
{
    return alvidaa_load_egl_display(dfb, report, report_info, stop);
}
#endif

int main(int argc, char **argv)
{
    /* This branch loads only libc/libdl: no vendor dlopen or graphics API call. */
    if (argc == 2 && strcmp(argv[1], "--runtime-check") == 0) {
        printf("ALVIDAA_RUNTIME_OK libc=%s pointer=%zu\n", gnu_get_libc_version(), sizeof(void *));
        return sizeof(void *) == 4 ? 0 : 1;
    }
    enum probe_mode mode;
    if (argc == 2 && strcmp(argv[1], "--attach-only") == 0) mode = PROBE_ATTACH_ONLY;
    else if (argc == 2 && strcmp(argv[1], "--invisible-window") == 0) mode = PROBE_INVISIBLE_WINDOW;
    else if (argc == 2 && strcmp(argv[1], "--colour-window") == 0) mode = PROBE_COLOUR_WINDOW;
#ifdef ALVIDAA_EGL_QUERY
    else if (argc == 2 && strcmp(argv[1], "--egl-query") == 0) mode = PROBE_QUERY_EGL;
    else if (argc == 2 && strcmp(argv[1], "--egl-display") == 0) mode = PROBE_DISPLAY_EGL;
#endif
    else return 64;
    const char *parent = getenv("ALVIDAA_TRIAL_PARENT");
    char *end = NULL;
    long pid = parent ? strtol(parent, &end, 10) : 0;
    struct stat world;
    if (geteuid() != 0 || !parent || !*parent || *end || pid <= 1 || pid != getppid() ||
        fcntl(3, F_GETFD) < 0 || stat("/proc/fusion/0", &world) != 0 || !S_ISDIR(world.st_mode))
        return 65;
    /* Parent marker/fd prevent accidental direct execution; not a root security boundary. */
    if (fcntl(3, F_SETFD, FD_CLOEXEC) < 0) return 65;
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = request_stop;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGTERM, &action, NULL) || sigaction(SIGINT, &action, NULL)) return 65;
    signal(SIGPIPE, SIG_IGN);
    report_status(PROBE_PREFLIGHT, DFB_OK, mode);
#ifdef ALVIDAA_EGL_QUERY
    if (mode == PROBE_QUERY_EGL) {
        int result = alvidaa_load_egl_query(report_status, report_info, cancelled);
        close(3);
        return result;
    }
#endif
    void *library = dlopen("/mslib/libdirectfb-1.4.so.0.2.0", RTLD_NOW | RTLD_GLOBAL);
    if (!library) { report_status(PROBE_PREFLIGHT, DFB_FAILURE, mode); return 66; }
    struct probe_api api = {
        .check_version = (const char *(*)(unsigned int, unsigned int, unsigned int))dlsym(library, "DirectFBCheckVersion"),
        .init = (DFBResult (*)(int *, char ***))dlsym(library, "DirectFBInit"),
        .set_option = (DFBResult (*)(const char *, const char *))dlsym(library, "DirectFBSetOption"),
        .create = (DFBResult (*)(IDirectFB **))dlsym(library, "DirectFBCreate"),
        .wait_ms = wait_ms,
#ifdef ALVIDAA_EGL_QUERY
        .egl_display = display_probe,
#endif
    };
    if (!api.check_version || !api.init || !api.set_option || !api.create) {
        report_status(PROBE_PREFLIGHT, DFB_FAILURE, mode);
        return 66;
    }
    /* Keep the library loaded through process exit; vendor threads may retain code pointers. */
    int result = alvidaa_native_probe(&api, mode, report_status, cancelled);
    close(3);
    return result;
}
#endif
