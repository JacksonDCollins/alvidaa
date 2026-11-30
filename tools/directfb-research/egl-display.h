#ifndef ALVIDAA_EGL_DISPLAY_H
#define ALVIDAA_EGL_DISPLAY_H
#include "egl-query.h"
struct egl_display_api {
    struct egl_query_api query;
    EGLDisplay (EGLAPIENTRY *platform_display)(unsigned int, void *, const EGLint *);
    unsigned int (EGLAPIENTRY *initialize)(EGLDisplay, EGLint *, EGLint *);
    unsigned int (EGLAPIENTRY *terminate)(EGLDisplay);
    DFBResult (*exercise)(void *, probe_info_reporter, int (*cancelled)(void), int *cleanup_verified);
};
DFBResult alvidaa_egl_display(IDirectFB *, const struct egl_display_api *,
                            probe_reporter, probe_info_reporter, int (*cancelled)(void));
#ifndef ALVIDAA_NATIVE_TEST
DFBResult alvidaa_load_egl_display(IDirectFB *, probe_reporter, probe_info_reporter,
                                 int (*cancelled)(void));
#endif
#endif
