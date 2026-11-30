#ifndef ALVIDAA_NATIVE_TEST
#define ALVIDAA_NATIVE_TEST 1
#endif
#ifndef ALVIDAA_FBO_HOST_TEST
#define ALVIDAA_FBO_HOST_TEST 1
#endif
#include "../egl-fbo.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <assert.h>
#include <string.h>
static unsigned int values[13];
static int checks, stop_at;
static int cancelled(void) { return ++checks >= stop_at; }
static void info(enum probe_info key, unsigned int value, enum probe_mode mode) {
    assert(mode == PROBE_DISPLAY_EGL && key >= 10 && key <= 12); values[key] = value;
}
static int run(unsigned int failure, int stop) {
    memset(values, 0, sizeof(values)); checks = 0; stop_at = stop;
    alvidaa_fbo_test_fail_at(failure);
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    assert(platform);
    EGLDisplay display = platform(EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    EGLint major, minor; assert(display != EGL_NO_DISPLAY && eglInitialize(display, &major, &minor));
    int cleaned = -1;
    DFBResult result = alvidaa_egl_fbo(display, info, cancelled, &cleaned);
    if (!failure && stop == 1000) {
        assert(result == DFB_OK && cleaned == 1);
        assert(values[10] == 63 && values[11] >= 301 && values[11] < 400 && values[12] == 11);
    } else {
        assert(result != DFB_OK);
        assert(cleaned == (failure == 13 || failure == 14 ? 0 : 1));
    }
    /* Fault injection can deliberately leave an unbound context for display cleanup. */
    assert(eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
    assert(eglTerminate(display));
    return checks;
}
int main(void) {
    int total = run(0, 1000);
    for (unsigned int fail = 1; fail <= 11; ++fail) run(fail, 1000);
    run(13, 1000); run(14, 1000);
    for (int stop = 1; stop <= total; ++stop) run(0, stop);
    return 0;
}
