#ifndef ALVIDAA_EGL_QUERY_H
#define ALVIDAA_EGL_QUERY_H
#include "native-probe.h"
#ifdef ALVIDAA_NATIVE_TEST
#include "tests/include/EGL/egl.h"
#else
#include <EGL/egl.h>
#endif

/* Standard EGL signatures; production builds use the pinned vendor headers. */
typedef void (EGLAPIENTRY *egl_query_proc)(void);
struct egl_query_api {
    const char *(EGLAPIENTRY *query_string)(EGLDisplay, EGLint);
    EGLint (EGLAPIENTRY *get_error)(void);
    egl_query_proc (EGLAPIENTRY *get_proc_address)(const char *);
};
int alvidaa_egl_query(const struct egl_query_api *, probe_reporter,
                     probe_info_reporter, int (*cancelled)(void));
#ifndef ALVIDAA_NATIVE_TEST
int alvidaa_load_egl_query(probe_reporter, probe_info_reporter, int (*cancelled)(void));
#endif
#endif
