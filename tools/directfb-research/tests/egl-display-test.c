#ifndef ALVIDAA_NATIVE_TEST
#define ALVIDAA_NATIVE_TEST 1
#endif
#include "../egl-display.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
static IDirectFB root;
static IDirectFBDisplayLayer layer;
static int calls, fail_at, cancel_at, error_at, roots, layers, terminates;
static EGLint error;
static unsigned int metadata[10];
static DFBResult reported;
static int step(void) { ++calls; if (calls == error_at) error = 0x3008; return calls != fail_at; }
static int cancelled(void) { return calls >= cancel_at; }
static DFBResult add_ref(IDirectFB *p) { assert(p == &root); if (!step()) return DFB_FAILURE; roots++; return DFB_OK; }
static DFBResult release_root(IDirectFB *p) { assert(p == &root && !layers); roots--; return step() ? DFB_OK : DFB_FAILURE; }
static DFBResult release_layer(IDirectFBDisplayLayer *p) { assert(p == &layer && roots); layers--; return step() ? DFB_OK : DFB_FAILURE; }
static DFBResult get_layer(IDirectFB *p, DFBDisplayLayerID id, IDirectFBDisplayLayer **out) {
    assert(p == &root && id == 1 && roots);
    if (!step()) { *out = (void *)(uintptr_t)1; return DFB_FAILURE; }
    *out = &layer; layers++; return DFB_OK;
}
static const char *query(EGLDisplay d, EGLint key) {
    assert(key == EGL_EXTENSIONS); if (!step()) return NULL;
    return d == EGL_NO_DISPLAY ? "EGL_EXT_platform_base EGL_MST_platform_directfb"
        : "EGL_KHR_no_config_context EGL_KHR_surfaceless_context EGL_KHR_image_base EGL_KHR_create_context";
}
static EGLint get_error(void) { EGLint value = error; error = EGL_SUCCESS; return value; }
static EGLDisplay display(unsigned int platform, void *p, const EGLint *attributes) {
    assert(platform == 0x3FF1 && !p && !attributes && roots && layers);
    return step() ? (EGLDisplay)(uintptr_t)2 : EGL_NO_DISPLAY;
}
static egl_query_proc resolve(const char *name) {
    assert(calls == 1 && !strcmp(name, "eglGetPlatformDisplayEXT"));
    return (egl_query_proc)display;
}
static unsigned int initialize(EGLDisplay d, EGLint *major, EGLint *minor) {
    assert(d == (EGLDisplay)(uintptr_t)2); *major = 1; *minor = 4; return step();
}
static unsigned int terminate(EGLDisplay d) {
    assert(d == (EGLDisplay)(uintptr_t)2 && roots && layers); terminates++; return step();
}
static void report(enum probe_stage stage, DFBResult value, enum probe_mode mode) {
    assert(stage == PROBE_EGL_DISPLAY_DONE && mode == PROBE_DISPLAY_EGL); reported = value;
}
static void info(enum probe_info key, unsigned int value, enum probe_mode mode) {
    assert(mode == PROBE_DISPLAY_EGL && (key == 1 || (key >= 5 && key <= 9))); metadata[key] = value;
}
static void reset(void) {
    calls = fail_at = error_at = roots = layers = terminates = 0; cancel_at = 100;
    error = EGL_SUCCESS; memset(metadata, 0, sizeof(metadata)); reported = DFB_FAILURE;
    root = (IDirectFB){.AddRef = add_ref, .GetDisplayLayer = get_layer, .Release = release_root};
    layer = (IDirectFBDisplayLayer){.Release = release_layer};
}
static DFBResult failed_exercise(void *d, probe_info_reporter emit, int (*stop)(void), int *cleaned) {
    assert(d == (void *)(uintptr_t)2 && emit == info && stop == cancelled && roots && layers);
    *cleaned = 0; return DFB_FAILURE;
}
int main(void) {
    const struct egl_display_api api = {{query, get_error, NULL}, display, initialize, terminate, NULL};
    reset(); assert(alvidaa_egl_display(&root, &api, report, info, cancelled) == DFB_OK);
    assert(reported == DFB_OK && calls == 9 && !roots && !layers && terminates == 1);
    assert(metadata[1] == 14 && metadata[9] == 6);
    assert(metadata[5] == 1 && metadata[6] == 4 && metadata[7] == 15 && metadata[8] == EGL_SUCCESS);
    reset(); struct egl_display_api late = api;
    late.platform_display = NULL; late.query.get_proc_address = resolve;
    assert(alvidaa_egl_display(&root, &late, report, info, cancelled) == DFB_OK);
    assert(!roots && !layers);
    for (int n = 1; n <= 9; ++n) {
        reset(); fail_at = n;
        assert(alvidaa_egl_display(&root, &api, report, info, cancelled) != DFB_OK);
        assert(reported != DFB_OK);
        if (n == 7) assert(roots == 1 && layers == 1); // Failed EGL teardown retains both interfaces.
        else if (n == 8) assert(roots == 1); // Failed layer release retains its root.
        else assert(!roots && !layers);
    }
    for (int n = 0; n <= 9; ++n) {
        reset(); cancel_at = n;
        assert(alvidaa_egl_display(&root, &api, report, info, cancelled) != DFB_OK);
        assert(!roots && !layers);
    }
    reset(); error_at = 4;
    assert(alvidaa_egl_display(&root, &api, report, info, cancelled) != DFB_OK);
    assert(!terminates && roots == 1 && layers == 1); // Never call through a failed display output.
    reset(); error_at = 7;
    assert(alvidaa_egl_display(&root, &api, report, info, cancelled) != DFB_OK);
    assert(terminates == 1 && roots == 1 && layers == 1);
    reset(); assert(alvidaa_egl_display(&root, NULL, report, info, cancelled) != DFB_OK);
    assert(!calls);
    reset(); struct egl_display_api unclean = api; unclean.exercise = failed_exercise;
    assert(alvidaa_egl_display(&root, &unclean, report, info, cancelled) != DFB_OK);
    assert(roots == 1 && layers == 1 && terminates == 1 && metadata[9] == 10);
    return 0;
}
