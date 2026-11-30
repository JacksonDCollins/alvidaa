#ifndef ALVIDAA_NATIVE_PROBE_H
#define ALVIDAA_NATIVE_PROBE_H
#ifdef ALVIDAA_NATIVE_TEST
#include "tests/include/directfb.h"
#else
#include <pthread.h>
#include <directfb.h>
#endif

/* Fixed, bounded build profiles; no arbitrary live geometry/duration flags. */
#ifdef ALVIDAA_COLOUR_CAPTURE
enum { COLOUR_WIDTH = 320, COLOUR_HEIGHT = 180, COLOUR_TICKS = 400 };
#elif defined(ALVIDAA_COLOUR_LARGE)
enum { COLOUR_WIDTH = 320, COLOUR_HEIGHT = 180, COLOUR_TICKS = 200 };
#else
enum { COLOUR_WIDTH = 64, COLOUR_HEIGHT = 32, COLOUR_TICKS = 40 };
#endif

#ifdef ALVIDAA_COLOUR_LAYER1
enum { COLOUR_LAYER = 1 };
#else
enum { COLOUR_LAYER = DLID_PRIMARY };
#endif

/* Fixed diagnostic protocol on fd 3; no vendor stdout or environment is retained. */
enum probe_stage { PROBE_VERSION = 1, PROBE_INIT, PROBE_OPTIONS, PROBE_ATTACH,
                   PROBE_WINDOW, PROBE_RELEASE, PROBE_COMPLETE, PROBE_CANCELLED,
                   PROBE_FAILED, PROBE_PREFLIGHT, PROBE_PAINTED, PROBE_VISIBLE, PROBE_HIDDEN,
                   PROBE_EGL_QUERY_DONE, PROBE_EGL_DISPLAY_DONE };
enum probe_mode { PROBE_ATTACH_ONLY = 1, PROBE_INVISIBLE_WINDOW = 2, PROBE_COLOUR_WINDOW = 3,
                  PROBE_QUERY_EGL = 4, PROBE_DISPLAY_EGL = 5 };
/* Separate INFO magic: these are metadata values, never DFBResult statuses. */
enum probe_info { INFO_EGL_CLIENT_FLAGS = 1, INFO_EGL_QUERY_ERROR,
                  INFO_EGL_QUERY_NULL, INFO_EGL_EXTENSION_LENGTH,
                  INFO_EGL_MAJOR, INFO_EGL_MINOR, INFO_EGL_DISPLAY_FLAGS, INFO_EGL_DISPLAY_ERROR,
                  INFO_EGL_OPERATION, INFO_EGL_FBO_FLAGS, INFO_EGL_GL_VERSION, INFO_EGL_FBO_OPERATION };
typedef void (*probe_info_reporter)(enum probe_info, unsigned int, enum probe_mode);
typedef void (*probe_reporter)(enum probe_stage, DFBResult, enum probe_mode);
struct probe_api {
    const char *(*check_version)(unsigned int, unsigned int, unsigned int);
    DFBResult (*init)(int *, char ***);
    DFBResult (*set_option)(const char *, const char *);
    DFBResult (*create)(IDirectFB **);
    int (*wait_ms)(unsigned int);
    DFBResult (*egl_display)(IDirectFB *, probe_reporter, int (*cancelled)(void));
};
int alvidaa_native_probe(const struct probe_api *, enum probe_mode, probe_reporter, int (*cancelled)(void));
DFBResult alvidaa_probe_invisible_window(IDirectFB *, DFBDisplayLayerID);
DFBResult alvidaa_probe_colour_window(IDirectFB *, DFBDisplayLayerID, probe_reporter,
                                     int (*cancelled)(void), int (*wait_ms)(unsigned int));
#endif
