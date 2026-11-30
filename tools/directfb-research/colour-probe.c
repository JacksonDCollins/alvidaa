#include "native-probe.h"
#include <stddef.h>

#ifdef ALVIDAA_COLOUR_UPLOAD
#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The fixed ARGB upload profile requires little-endian pixels"
#endif
static DFBResult upload_cyan(IDirectFBSurface *surface, int (*cancelled)(void))
{
    DFBSurfacePixelFormat format = DSPF_UNKNOWN;
    DFBResult result = surface->GetPixelFormat(surface, &format);
    if (result != DFB_OK) return result;
    if (format != DSPF_ARGB || cancelled()) return DFB_FAILURE;
    void *data = NULL;
    int pitch = 0;
    result = surface->Lock(surface, DSLF_WRITE, &data, &pitch);
    /* A failed acquisition may leave poisoned outputs; it owns no unlock. */
    if (result != DFB_OK) return result;
    if (!data || pitch < COLOUR_WIDTH * 4 || pitch > COLOUR_WIDTH * 4 + 65536) {
        result = DFB_FAILURE;
    } else {
        for (int y = 0; y < COLOUR_HEIGHT; ++y) {
            if (cancelled()) { result = DFB_FAILURE; break; }
            unsigned char *row = (unsigned char *)data + (size_t)y * (size_t)pitch;
            for (int x = 0; x < COLOUR_WIDTH; ++x) {
                row[4*x] = 255; row[4*x+1] = 192;
                row[4*x+2] = 0; row[4*x+3] = 255;
            }
        }
    }
    /* Every successful lock is balanced, including null/invalid/cancelled output. */
    DFBResult cleanup = surface->Unlock(surface);
    return result != DFB_OK ? result : cleanup;
}
#endif

/* One fixed-profile cyan ghost window, no input/focus/mode changes. The independent
 * guardian still bounds the process: vendor calls themselves can block. */
DFBResult alvidaa_probe_colour_window(IDirectFB *dfb, DFBDisplayLayerID id,
                                     probe_reporter report, int (*cancelled)(void),
                                     int (*wait_ms)(unsigned int))
{
    IDirectFBDisplayLayer *layer = NULL;
    IDirectFBWindow *window = NULL;
    IDirectFBSurface *surface = NULL;
    DFBResult result = DFB_OK, cleanup;
    unsigned char opacity = 255;
    int width = 0, height = 0;
    const DFBWindowDescription description = {
        .flags = DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_POSX | DWDESC_POSY | DWDESC_OPTIONS
#ifdef ALVIDAA_COLOUR_UPLOAD
                 | DWDESC_PIXELFORMAT
#endif
                 ,
        .width = COLOUR_WIDTH, .height = COLOUR_HEIGHT, .posx = 32, .posy = 32, .options = DWOP_GHOST,
#ifdef ALVIDAA_COLOUR_UPLOAD
        .pixelformat = DSPF_ARGB,
#endif
    };
    if (!dfb || !report || !cancelled || !wait_ms) return DFB_INVARG;
#define STEP(call) do { \
    if (cancelled()) { result = DFB_FAILURE; goto finish; } \
    result = (call); if (result != DFB_OK) goto finish; \
} while (0)
#define ACQUIRE(call, handle) do { \
    if (cancelled()) { result = DFB_FAILURE; goto finish; } \
    result = (call); if (result != DFB_OK) { handle = NULL; goto finish; } \
} while (0)
    ACQUIRE(dfb->GetDisplayLayer(dfb, id, &layer), layer);
    if (!layer) { result = DFB_FAILURE; goto finish; }
    ACQUIRE(layer->CreateWindow(layer, &description, &window), window);
    if (!window) { result = DFB_FAILURE; goto finish; }
    STEP(window->GetOpacity(window, &opacity));
    if (opacity != 0) { result = DFB_FAILURE; goto finish; }
    ACQUIRE(window->GetSurface(window, &surface), surface);
    if (!surface) { result = DFB_FAILURE; goto finish; }
    STEP(surface->GetSize(surface, &width, &height));
    if (width != COLOUR_WIDTH || height != COLOUR_HEIGHT) { result = DFB_FAILURE; goto finish; }
#ifdef ALVIDAA_COLOUR_UPLOAD
    STEP(upload_cyan(surface, cancelled));
#else
    STEP(surface->Clear(surface, 0, 192, 255, 255));
#endif
    STEP(surface->Flip(surface, NULL, DSFLIP_NONE));
    STEP(window->GetOpacity(window, &opacity));
    if (opacity != 0) { result = DFB_FAILURE; goto finish; }
    report(PROBE_PAINTED, DFB_OK, PROBE_COLOUR_WINDOW);
    STEP(window->SetOpacity(window, 255));
    STEP(window->GetOpacity(window, &opacity));
    if (opacity != 255) { result = DFB_FAILURE; goto finish; }
    report(PROBE_VISIBLE, DFB_OK, PROBE_COLOUR_WINDOW);
    for (unsigned int i = 0; i < COLOUR_TICKS; ++i) {
        if (cancelled() || wait_ms(50) != 0) { result = DFB_FAILURE; break; }
    }
finish:
    if (window) {
        cleanup = window->SetOpacity(window, 0);
        if (cleanup == DFB_OK) {
            cleanup = window->GetOpacity(window, &opacity);
            if (cleanup == DFB_OK && opacity != 0) cleanup = DFB_FAILURE;
        }
        report(PROBE_HIDDEN, cleanup, PROBE_COLOUR_WINDOW);
        if (result == DFB_OK) result = cleanup;
    }
    if (surface) {
        cleanup = surface->Release(surface);
        if (result == DFB_OK) result = cleanup;
    }
    if (window) {
        cleanup = window->Destroy(window);
        if (result == DFB_OK) result = cleanup;
        cleanup = window->Release(window);
        if (result == DFB_OK) result = cleanup;
    }
    if (layer) {
        cleanup = layer->Release(layer);
        if (result == DFB_OK) result = cleanup;
    }
#undef ACQUIRE
#undef STEP
    return result;
}
