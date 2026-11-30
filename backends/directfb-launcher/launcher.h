/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ALVIDAA_DIRECTFB_LAUNCHER_H
#define ALVIDAA_DIRECTFB_LAUNCHER_H
#include <pthread.h>
#include <directfb.h>
#include <stdint.h>

#include "model.h"
DFBResult launcher_draw(IDirectFBSurface *, int width, int height, const struct launcher_model *);
struct launcher_clock {
    uint64_t (*now_ms)(void);
    int (*cancelled)(void);
    int (*wait_ms)(unsigned);
    void (*presented)(void);
    void (*released)(void);
};
/* Caller supplies an already verified slave connection. Never changes a layer's mode. */
DFBResult launcher_run(IDirectFB *, DFBDisplayLayerID, unsigned duration_ms, const struct launcher_clock *);
/* Owned native key route: 1=event, 0=empty, -1=failed. Window keys are ignored. */
typedef int (*launcher_input)(enum launcher_key *, int *down);
DFBResult launcher_run_owned_input(IDirectFB *, DFBDisplayLayerID, unsigned duration_ms,
                                  const struct launcher_clock *, launcher_input);
/* Persistent model for an owned session; existing entry points retain local state. */
DFBResult launcher_run_owned_model(IDirectFB *, DFBDisplayLayerID, unsigned duration_ms,
                                  const struct launcher_clock *, launcher_input,
                                  struct launcher_model *);
/* Optional presentation; ownership, cancellation and cleanup stay in window.c.
 * poll: 1=changed, 0=unchanged, -1=failed. Input is still an owned key route. */
struct launcher_presentation {
    DFBResult (*draw)(IDirectFBSurface *, int, int, void *);
    int (*poll)(void *);
    void *context;
    /* Optional PRE-teardown barrier: 1=settled, 0=retain resources and poll,
     * -1=forced loss (release resources, never attest clean handoff).
     * forced covers window loss/destruction or renderer failure; the caller
     * must also check external ownership on EVERY invocation. */
    int (*prepare_release)(void *, int forced);
    /* Optional: 1 while live video is shown under the UI; window.c then hides
     * the window (opacity 0) and restores opacity 255 after the next frame. */
    int (*transparent)(void *);
    /* Optional: names a DirectFB call that failed on the transparent path. */
    void (*call_failed)(void *, const char *call, int result);
};
DFBResult launcher_run_owned_ui(IDirectFB *, DFBDisplayLayerID, unsigned duration_ms,
                               const struct launcher_clock *, launcher_input,
                               const struct launcher_presentation *);
#endif
