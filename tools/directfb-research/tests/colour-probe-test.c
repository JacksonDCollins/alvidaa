#define ALVIDAA_NATIVE_TEST 1
#include "../native-probe.h"
#include <assert.h>
#include <stddef.h>
#include <limits.h>
#include <string.h>

static IDirectFB root;
static IDirectFBDisplayLayer layer;
static IDirectFBWindow window;
static IDirectFBSurface surface;
static unsigned mask, seen, null_handle;
static int opacity, reads, hiding, showing, waits, cancel_after, delay_failure, wrong_size, cancel_on_paint, poison, auto_show;
static int painted, visible, hidden;
#ifdef ALVIDAA_COLOUR_UPLOAD
static int wrong_format, bad_mapping, lock_owned, cancel_in_lock;
static unsigned char pixels[COLOUR_HEIGHT * (COLOUR_WIDTH * 4 + 16) + 32];
enum { LAST_CALL = 18 };
#else
enum { LAST_CALL = 16 };
#endif
static DFBResult call(unsigned id) { seen |= 1u << id; return mask & (1u << id) ? -100 - (int)id : DFB_OK; }
static DFBResult get_layer(IDirectFB *self, DFBDisplayLayerID id, IDirectFBDisplayLayer **out)
{ assert(self == &root && id == COLOUR_LAYER); DFBResult r = call(1); if (!r && null_handle != 1) *out = &layer; if (r && poison) *out = (IDirectFBDisplayLayer *)1; return r; }
static DFBResult create_window(IDirectFBDisplayLayer *self, const DFBWindowDescription *d, IDirectFBWindow **out)
{
    assert(self == &layer && d->width == COLOUR_WIDTH && d->height == COLOUR_HEIGHT && d->posx == 32 && d->posy == 32 && d->options == DWOP_GHOST && (d->flags & DWDESC_OPTIONS));
#ifdef ALVIDAA_COLOUR_UPLOAD
    assert((d->flags & DWDESC_PIXELFORMAT) && d->pixelformat == DSPF_ARGB);
#endif
    DFBResult r = call(2);
    if (!r && null_handle != 2) *out = &window;
    if (r && poison) *out = (IDirectFBWindow *)1;
    return r;
}
#ifdef ALVIDAA_COLOUR_UPLOAD
static DFBResult pixel_format(IDirectFBSurface *self, DFBSurfacePixelFormat *out)
{ assert(self == &surface); *out = wrong_format ? DSPF_UNKNOWN : DSPF_ARGB; return call(6); }
static DFBResult lock(IDirectFBSurface *self, DFBSurfaceLockFlags flags, void **out, int *pitch)
{
    assert(self == &surface && flags == DSLF_WRITE && !lock_owned && opacity == 0);
    DFBResult result = call(17);
    if (result) { *out = (void *)1; *pitch = INT_MAX; return result; }
    lock_owned = 1; *out = bad_mapping == 1 ? NULL : pixels + 16;
    *pitch = bad_mapping == 2 ? COLOUR_WIDTH * 4 - 1 : bad_mapping == 3 ? -1 : bad_mapping == 4 ? INT_MAX : COLOUR_WIDTH * 4 + 16;
    if (cancel_in_lock) cancel_after = 0;
    return DFB_OK;
}
static DFBResult unlock(IDirectFBSurface *self)
{ assert(self == &surface && lock_owned); lock_owned = 0; return call(18); }
static void check_pixels(void)
{
    assert(!lock_owned);
    for (int i = 0; i < 16; ++i) assert(pixels[i] == 0x5a && pixels[sizeof(pixels)-1-i] == 0x5a);
    for (int y = 0; y < COLOUR_HEIGHT; ++y) {
        unsigned char *row = pixels + 16 + y * (COLOUR_WIDTH * 4 + 16);
        for (int x = 0; x < COLOUR_WIDTH; ++x)
            assert(row[4*x] == 255 && row[4*x+1] == 192 && row[4*x+2] == 0 && row[4*x+3] == 255);
        for (int x = COLOUR_WIDTH * 4; x < COLOUR_WIDTH * 4 + 16; ++x) assert(row[x] == 0x5a);
    }
}
#endif
static DFBResult get_opacity(IDirectFBWindow *self, unsigned char *out)
{ assert(self == &window); *out = opacity; return call(hiding ? 11 : (++reads == 1 ? 3 : (showing ? 9 : 16))); }
static DFBResult set_opacity(IDirectFBWindow *self, unsigned char value)
{ assert(self == &window); if (!value) hiding = 1; else showing = 1; DFBResult r = call(value ? 8 : 10); if (!r) opacity = value; return r; }
static DFBResult get_surface(IDirectFBWindow *self, IDirectFBSurface **out)
{ assert(self == &window); DFBResult r = call(4); if (!r && null_handle != 3) *out = &surface; if (r && poison) *out = (IDirectFBSurface *)1; return r; }
static DFBResult get_size(IDirectFBSurface *self, int *w, int *h)
{ assert(self == &surface); *w = wrong_size ? COLOUR_WIDTH + 1 : COLOUR_WIDTH; *h = COLOUR_HEIGHT; return call(5); }
static DFBResult clear(IDirectFBSurface *self, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{ assert(self == &surface && r == 0 && g == 192 && b == 255 && a == 255 && opacity == 0); return call(6); }
static DFBResult flip(IDirectFBSurface *self, const DFBRegion *region, DFBSurfaceFlipFlags flags)
{
    assert(self == &surface && !region && flags == DSFLIP_NONE && opacity == 0);
#ifdef ALVIDAA_COLOUR_UPLOAD
    check_pixels();
#endif
    if (auto_show) opacity = 255;
    return call(7);
}
static DFBResult release_surface(IDirectFBSurface *self) { assert(self == &surface); return call(12); }
static DFBResult destroy(IDirectFBWindow *self) { assert(self == &window); return call(13); }
static DFBResult release_window(IDirectFBWindow *self) { assert(self == &window); return call(14); }
static DFBResult release_layer(IDirectFBDisplayLayer *self) { assert(self == &layer); return call(15); }
static void report(enum probe_stage stage, DFBResult result, enum probe_mode mode)
{ assert(mode == PROBE_COLOUR_WINDOW); if (stage == PROBE_PAINTED) { assert(!result); painted++; } else if (stage == PROBE_VISIBLE) { assert(!result && opacity == 255); visible++; } else { assert(stage == PROBE_HIDDEN); hidden++; } }
static int stopped(void)
{ return (cancel_on_paint && painted) || waits >= cancel_after; }
static int delay(unsigned int ms)
{ assert(ms == 50 && opacity == 255); return ++waits == delay_failure ? -1 : 0; }
static void reset(void)
{
    mask = seen = null_handle = 0; opacity = reads = hiding = waits = wrong_size = cancel_on_paint = 0;
    painted = visible = hidden = showing = poison = auto_show = 0; cancel_after = delay_failure = 1000;
    root = (IDirectFB){.GetDisplayLayer = get_layer};
    layer = (IDirectFBDisplayLayer){.CreateWindow = create_window, .Release = release_layer};
    window = (IDirectFBWindow){.GetOpacity = get_opacity, .SetOpacity = set_opacity,
        .GetSurface = get_surface, .Destroy = destroy, .Release = release_window};
    surface = (IDirectFBSurface){.GetSize = get_size, .Clear = clear, .Flip = flip, .Release = release_surface};
#ifdef ALVIDAA_COLOUR_UPLOAD
    wrong_format = bad_mapping = lock_owned = cancel_in_lock = 0;
    memset(pixels, 0x5a, sizeof(pixels));
    surface.GetPixelFormat = pixel_format; surface.Lock = lock; surface.Unlock = unlock;
#endif
}
static DFBResult run(void) { return alvidaa_probe_colour_window(&root, COLOUR_LAYER, report, stopped, delay); }
int main(void)
{
    reset(); assert(run() == DFB_OK && waits == COLOUR_TICKS && painted == 1 && visible == 1 && hidden == 1 && opacity == 0);
    assert(seen == ((1u << (LAST_CALL + 1)) - 2));
    for (unsigned i = 1; i <= LAST_CALL; ++i) {
        reset(); mask = 1u << i; assert(run() == -100 - (int)i);
        if (i >= 3) assert((seen & (1u << 13)) && (seen & (1u << 14)));
        if (i >= 2) assert(seen & (1u << 15));
        if (i <= 7 || i >= 17) assert(!visible);
    }
    for (unsigned i = 1; i <= 3; ++i) { reset(); null_handle = i; assert(run() == DFB_FAILURE && !visible); }
    for (unsigned i = 1; i <= 4; ++i) {
        if (i == 3) continue;
        reset(); mask = 1u << i; poison = 1; assert(run() == -100 - (int)i);
    }
    reset(); auto_show = 1; assert(run() == DFB_FAILURE && opacity == 0 && !visible);
    reset(); wrong_size = 1; assert(run() == DFB_FAILURE && !painted && !visible);
    reset(); opacity = 255; assert(run() == DFB_FAILURE && opacity == 0 && !visible);
    reset(); cancel_after = 0; assert(run() == DFB_FAILURE && !seen);
    reset(); cancel_on_paint = 1; assert(run() == DFB_FAILURE && painted && !visible && opacity == 0);
    reset(); cancel_after = 7; assert(run() == DFB_FAILURE && waits == 7 && opacity == 0);
    reset(); delay_failure = 4; assert(run() == DFB_FAILURE && waits == 4 && opacity == 0);
    reset(); mask = (1u << 6) | (1u << 10); assert(run() == -106 && (seen & (1u << 15)));
    reset(); assert(alvidaa_probe_colour_window(NULL, 0, report, stopped, delay) == DFB_INVARG);
#ifdef ALVIDAA_COLOUR_UPLOAD
    reset(); wrong_format = 1; assert(run() == DFB_FAILURE && !(seen & (1u << 17)) && !visible);
    for (int i = 1; i <= 4; ++i) {
        reset(); bad_mapping = i;
        assert(run() == DFB_FAILURE && (seen & (1u << 18)) && !lock_owned && !visible);
    }
    reset(); mask = 1u << 17; assert(run() == -117 && !(seen & (1u << 18)));
    reset(); bad_mapping = 1; mask = 1u << 18; assert(run() == DFB_FAILURE && !lock_owned);
    reset(); cancel_in_lock = 1; assert(run() == DFB_FAILURE && !lock_owned && !painted && pixels[16] == 0x5a);
#endif
    return 0;
}
