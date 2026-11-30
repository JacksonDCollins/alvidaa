#define ALVIDAA_NATIVE_TEST 1
#include "../egl-query.h"
#include <assert.h>
#include <string.h>

static const char *text;
static EGLint error;
static int proc_available, calls, stop_after, complete, failed;
static unsigned values[5], seen;
static void dummy(void) {}
static const char *query(EGLDisplay display, EGLint name)
{ assert(display == EGL_NO_DISPLAY && name == EGL_EXTENSIONS); ++calls; return text; }
static EGLint get_error(void) { ++calls; return error; }
static egl_query_proc get_proc(const char *name)
{ assert(strcmp(name, "eglGetPlatformDisplayEXT") == 0); ++calls; return proc_available ? dummy : NULL; }
static int cancelled(void) { return calls >= stop_after; }
static void report(enum probe_stage stage, DFBResult status, enum probe_mode mode)
{
    assert(mode == PROBE_QUERY_EGL);
    if (stage == PROBE_COMPLETE) { assert(status == DFB_OK && seen == 30); ++complete; }
    else if (stage == PROBE_FAILED) { assert(status != DFB_OK); ++failed; }
    else assert(stage == PROBE_EGL_QUERY_DONE && status == DFB_OK);
}
static void info(enum probe_info key, unsigned value, enum probe_mode mode)
{ assert(mode == PROBE_QUERY_EGL && key >= 1 && key <= 4 && !(seen & (1u << key))); seen |= 1u << key; values[key] = value; }
static const struct egl_query_api api = { query, get_error, get_proc };
static void reset(void)
{
    text = "EGL_EXT_client_extensions EGL_EXT_platform_base EGL_MST_platform_directfb";
    error = EGL_SUCCESS; proc_available = 1; calls = complete = failed = seen = 0;
    stop_after = 100; memset(values, 0, sizeof(values));
}
static int run(void) { return alvidaa_egl_query(&api, report, info, cancelled); }
int main(void)
{
    reset(); assert(run() == 0 && complete == 1 && !failed && values[1] == 15 && values[2] == EGL_SUCCESS && !values[3]);
    reset(); text = NULL; error = EGL_BAD_DISPLAY;
    assert(run() == 0 && values[1] == 8 && values[2] == EGL_BAD_DISPLAY && values[3] == 1 && values[4] == 0);
    reset(); text = ""; proc_available = 0; assert(run() == 0 && values[1] == 0 && values[4] == 0);
    reset(); text = " EGL_EXT_platform_base_FAKE prefixEGL_MST_platform_directfb ";
    assert(run() == 0 && values[1] == 8);
    reset(); text = "  EGL_EXT_platform_base  EGL_MST_platform_directfb "; assert(run() == 0 && values[1] == 14);
    reset(); error = EGL_BAD_DISPLAY; assert(run() == 0 && values[1] == 8);
    char oversized[16384]; memset(oversized, 'x', sizeof(oversized));
    reset(); text = oversized; assert(run() == 1 && failed == 1 && !seen);
    for (int stop = 0; stop <= 4; ++stop) { reset(); stop_after = stop; assert(run() == 1 && failed == 1 && !complete); }
    reset(); assert(alvidaa_egl_query(NULL, report, info, cancelled) == 1);
    reset(); struct egl_query_api missing = api; missing.get_proc_address = NULL;
    assert(alvidaa_egl_query(&missing, report, info, cancelled) == 1);
    return 0;
}
