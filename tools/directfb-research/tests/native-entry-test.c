#define ALVIDAA_NATIVE_TEST 1
#include "../native-probe.h"
#include <assert.h>
#include <string.h>

static unsigned failures;
static int calls, released, windows, option, cancel_after, null_create;
static enum probe_stage last_stage;
static IDirectFB dfb;
static DFBResult step(int expected)
{
    assert(expected > calls);
    calls = expected;
    return failures & (1u << expected) ? -100 - expected : DFB_OK;
}
static const char *version(unsigned a, unsigned b, unsigned c)
{
    assert(a == 1 && b == 4 && c == 2);
    return step(1) ? "mismatch" : NULL;
}
static DFBResult initialize(int *argc, char ***argv)
{
    assert(*argc == 1 && strcmp((*argv)[0], "alvidaa-directfb-probe") == 0);
    return step(2);
}
static DFBResult set_option(const char *name, const char *value)
{
    const char *names[] = {"session", "force-slave", "no-init-layer", "no-sighandler"};
    assert(option < 4 && strcmp(name, names[option]) == 0);
    if (option == 0) assert(value && strcmp(value, "0") == 0);
    else assert(value == NULL);
    return step(3 + option++);
}
static DFBResult create(IDirectFB **out)
{
    assert(option == 4);
    DFBResult result = step(7);
    if (!result && !null_create) *out = &dfb;
    if (result) *out = (IDirectFB *)1; /* Failed constructor output is unusable. */
    return result;
}
DFBResult alvidaa_probe_invisible_window(IDirectFB *self, DFBDisplayLayerID id)
{
    assert(self == &dfb && id == DLID_PRIMARY);
    windows++;
    return step(8);
}
static int wait_ms(unsigned int milliseconds) { assert(milliseconds == 50); return 0; }
DFBResult alvidaa_probe_colour_window(IDirectFB *self, DFBDisplayLayerID id,
                                     probe_reporter reporter, int (*stop)(void),
                                     int (*wait)(unsigned int))
{
    assert(reporter && stop && wait == wait_ms);
    assert(self == &dfb && id == COLOUR_LAYER);
    windows++;
    return step(8);
}
static DFBResult release(IDirectFB *self)
{
    assert(self == &dfb);
    released++;
    return step(9);
}
static void report(enum probe_stage stage, DFBResult result, enum probe_mode mode)
{
    assert(mode == PROBE_ATTACH_ONLY || mode == PROBE_INVISIBLE_WINDOW || mode == PROBE_COLOUR_WINDOW || mode == PROBE_DISPLAY_EGL);
    if (stage == PROBE_COMPLETE) assert(result == DFB_OK);
    last_stage = stage;
}
static int cancelled(void) { return calls >= cancel_after; }
static DFBResult display_stub(IDirectFB *self, probe_reporter emit, int (*stop)(void))
{
    assert(self == &dfb && emit == report && stop == cancelled);
    return step(8);
}
static const struct probe_api api = {version, initialize, set_option, create, wait_ms, NULL};
static void reset(void)
{
    failures = 0; calls = released = windows = option = null_create = 0;
    cancel_after = 100; last_stage = 0;
    dfb = (IDirectFB){.Release = release};
}
int main(void)
{
    reset();
    assert(alvidaa_native_probe(&api, PROBE_ATTACH_ONLY, report, cancelled) == 0);
    assert(!windows && released == 1 && last_stage == PROBE_COMPLETE);
    reset();
    assert(alvidaa_native_probe(&api, PROBE_INVISIBLE_WINDOW, report, cancelled) == 0);
    assert(windows == 1 && released == 1 && last_stage == PROBE_COMPLETE);
    reset();
    assert(alvidaa_native_probe(&api, PROBE_COLOUR_WINDOW, report, cancelled) == 0);
    assert(windows == 1 && released == 1 && last_stage == PROBE_COMPLETE);
    for (int fail = 1; fail <= 9; ++fail) {
        reset(); failures = 1u << fail;
        assert(alvidaa_native_probe(&api, PROBE_INVISIBLE_WINDOW, report, cancelled) == 1);
        assert(released == (fail >= 8) && last_stage == PROBE_FAILED);
    }
    const int cancellations[] = {0, 2, 6, 7, 8};
    for (unsigned i = 0; i < sizeof(cancellations) / sizeof(cancellations[0]); ++i) {
        reset(); cancel_after = cancellations[i];
        assert(alvidaa_native_probe(&api, PROBE_INVISIBLE_WINDOW, report, cancelled) == 1);
        assert(released == (cancel_after >= 7) && last_stage == PROBE_FAILED);
    }
    reset(); null_create = 1;
    assert(alvidaa_native_probe(&api, PROBE_INVISIBLE_WINDOW, report, cancelled) == 1);
    assert(!windows && !released);
    reset();
    assert(alvidaa_native_probe(&api, PROBE_DISPLAY_EGL, report, cancelled) == 1 && calls == 0);
    struct probe_api display_api = api;
    display_api.egl_display = display_stub;
    assert(alvidaa_native_probe(&display_api, PROBE_DISPLAY_EGL, report, cancelled) == 0);
    assert(!windows && released == 1 && last_stage == PROBE_COMPLETE);
    reset(); failures = 1u << 8;
    assert(alvidaa_native_probe(&display_api, PROBE_DISPLAY_EGL, report, cancelled) == 1);
    assert(!windows && released == 1 && last_stage == PROBE_FAILED);
    reset();
    assert(alvidaa_native_probe(&api, 99, report, cancelled) == 1 && calls == 0);
    return 0;
}
