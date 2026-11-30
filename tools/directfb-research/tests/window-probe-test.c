#include <assert.h>
#include "include/directfb.h"
#include <stddef.h>

DFBResult alvidaa_probe_invisible_window(IDirectFB *, DFBDisplayLayerID);

static unsigned failures;
static unsigned char initial_opacity;
static int missing_layer, missing_window;
static int calls[10], count;
static IDirectFBWindow window;
static IDirectFBDisplayLayer layer;
static IDirectFB dfb;

static int record(int step)
{
    assert(count < 10);
    calls[count++] = step;
    return failures & (1u << step) ? -100 - step : DFB_OK;
}

static DFBResult get_layer(IDirectFB *self, DFBDisplayLayerID id, IDirectFBDisplayLayer **out)
{
    assert(self == &dfb && id == 7); /* Caller selects the verified layer. */
    int result = record(1);
    if (result == DFB_OK && !missing_layer)
        *out = &layer;
    return result;
}

static DFBResult create_window(IDirectFBDisplayLayer *self, const DFBWindowDescription *desc,
                               IDirectFBWindow **out)
{
    assert(self == &layer);
    assert(desc->flags == (DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_POSX | DWDESC_POSY | DWDESC_OPTIONS));
    assert(desc->width == 64 && desc->height == 32 && desc->posx == 32 && desc->posy == 32);
    assert(desc->options == DWOP_GHOST);
    int result = record(2);
    if (result == DFB_OK && !missing_window)
        *out = &window;
    return result;
}

static DFBResult get_opacity(IDirectFBWindow *self, unsigned char *out)
{
    assert(self == &window);
    *out = initial_opacity;
    return record(3);
}

static DFBResult hide(IDirectFBWindow *self, unsigned char opacity)
{
    assert(self == &window && opacity == 0);
    return record(4);
}

static DFBResult destroy(IDirectFBWindow *self)
{
    assert(self == &window);
    return record(5);
}

static DFBResult release_window(IDirectFBWindow *self)
{
    assert(self == &window);
    return record(6);
}

static DFBResult release_layer(IDirectFBDisplayLayer *self)
{
    assert(self == &layer);
    return record(7);
}

static void expect(int expected, const int *sequence, int length)
{
    count = 0;
    assert(alvidaa_probe_invisible_window(&dfb, 7) == expected);
    assert(count == length);
    for (int i = 0; i < length; ++i)
        assert(calls[i] == sequence[i]);
}

int main(void)
{
    const int all[] = {1, 2, 3, 4, 5, 6, 7};
    const int create_failed[] = {1, 2, 7};
    window = (IDirectFBWindow){.GetOpacity = get_opacity, .SetOpacity = hide,
                             .Destroy = destroy, .Release = release_window};
    layer = (IDirectFBDisplayLayer){create_window, release_layer};
    dfb = (IDirectFB){.GetDisplayLayer = get_layer};
    expect(DFB_OK, all, 7);
    for (int step = 1; step <= 7; ++step) {
        failures = 1u << step;
        expect(-100 - step, step == 2 ? create_failed : all, step == 1 ? 1 : step == 2 ? 3 : 7);
    }
    failures = (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7);
    expect(-103, all, 7); /* Cleanup failure must not hide the original failure. */
    failures = 0;
    initial_opacity = 255;
    expect(DFB_FAILURE, all, 7);
    initial_opacity = 0;
    missing_layer = 1;
    expect(DFB_FAILURE, all, 1);
    missing_layer = 0;
    missing_window = 1;
    expect(DFB_FAILURE, create_failed, 3);
    count = 0;
    assert(alvidaa_probe_invisible_window(NULL, 7) == DFB_INVARG);
    assert(count == 0);
    return 0;
}
