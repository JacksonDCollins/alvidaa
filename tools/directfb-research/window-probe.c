/* Compile-only experiment body. No main, attachment, input, or layer setup. */
#include <stddef.h>
/* Required by the original vendor headers. */
#include <pthread.h>
#include <directfb.h>

/*
 * The caller must own a verified slave connection and select an existing layer.
 * This is not a read-only operation: creation invokes the shared WM.
 * Return the first error, but attempt every cleanup step after acquiring a handle.
 */
DFBResult alvidaa_probe_invisible_window(IDirectFB *dfb, DFBDisplayLayerID layer_id)
{
    IDirectFBDisplayLayer *layer = NULL;
    IDirectFBWindow *window = NULL;
    DFBResult result;
    DFBResult cleanup;
    unsigned char opacity = 255;
    const DFBWindowDescription description = {
        .flags = DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_POSX | DWDESC_POSY | DWDESC_OPTIONS,
        .width = 64,
        .height = 32,
        .posx = 32,
        .posy = 32,
        /* Set before insertion, not via SetOptions after focus selection. */
        .options = DWOP_GHOST,
    };

    if (!dfb)
        return DFB_INVARG;
    result = dfb->GetDisplayLayer(dfb, layer_id, &layer);
    if (result != DFB_OK)
        return result;
    if (!layer)
        return DFB_FAILURE;

    result = layer->CreateWindow(layer, &description, &window);
    if (result != DFB_OK)
        goto release_layer;
    if (!window) {
        result = DFB_FAILURE;
        goto release_layer;
    }

    result = window->GetOpacity(window, &opacity);
    if (result == DFB_OK && opacity != 0)
        result = DFB_FAILURE;

    /* Hide before destruction, even if readback failed or was unexpectedly visible. */
    cleanup = window->SetOpacity(window, 0);
    if (result == DFB_OK)
        result = cleanup;
    cleanup = window->Destroy(window);
    if (result == DFB_OK)
        result = cleanup;
    cleanup = window->Release(window);
    if (result == DFB_OK)
        result = cleanup;

release_layer:
    cleanup = layer->Release(layer);
    if (result == DFB_OK)
        result = cleanup;
    return result;
}
