#include "egl-display.h"
#include <string.h>

static int extension(const char *text, const char *name)
{
    size_t length = 0, n = strlen(name);
    if (!text) return 0;
    while (length < 16384 && text[length]) ++length;
    if (length == 16384) return 0;
    for (size_t i = 0; i + n <= length; ++i)
        if ((!i || text[i - 1] == ' ') && !memcmp(text + i, name, n)
            && (i + n == length || text[i + n] == ' ')) return 1;
    return 0;
}

DFBResult alvidaa_egl_display(IDirectFB *dfb, const struct egl_display_api *api,
                            probe_reporter report, probe_info_reporter info, int (*cancelled)(void))
{
    IDirectFBDisplayLayer *layer = NULL;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLint major = 0, minor = 0, error = EGL_SUCCESS;
    unsigned int flags = 0, client_flags = 0, operation = 0;
    EGLDisplay (EGLAPIENTRY *platform_display)(unsigned int, void *, const EGLint *) = NULL;
    int root_retained = 0, keep_lease = 0;
    DFBResult result = DFB_FAILURE;
    if (!dfb || !api || !api->query.query_string || !api->query.get_error ||
        (!api->platform_display && !api->query.get_proc_address) ||
        !api->initialize || !api->terminate || cancelled()) goto done;
    operation = 1;
    (void)api->query.get_error();
    const char *client = api->query.query_string(EGL_NO_DISPLAY, EGL_EXTENSIONS);
    error = api->query.get_error();
    if (error != EGL_SUCCESS || cancelled()) goto done;
    if (extension(client, "EGL_EXT_client_extensions")) client_flags |= 1;
    if (extension(client, "EGL_EXT_platform_base")) client_flags |= 2;
    if (extension(client, "EGL_MST_platform_directfb")) client_flags |= 4;
    platform_display = api->platform_display;
    if (!platform_display && api->query.get_proc_address)
        platform_display = (EGLDisplay (EGLAPIENTRY *)(unsigned int, void *, const EGLint *))api->query.get_proc_address("eglGetPlatformDisplayEXT");
    if (platform_display) client_flags |= 8;
    if ((client_flags & 14) != 14 || cancelled()) goto done;
    operation = 2;
    result = dfb->AddRef(dfb);
    if (result != DFB_OK) goto done;
    root_retained = 1;
    if (cancelled()) goto done;
    operation = 3;
    result = dfb->GetDisplayLayer(dfb, 1, &layer);
    if (result != DFB_OK) { layer = NULL; goto done; }
    result = DFB_FAILURE;
    if (!layer || cancelled()) goto done;
    /* Pinned Mali's explicit DirectFB platform rejects every non-null native
       handle (factory 0x42088980, table 0x42e00044). Not eglGetDisplay fallback. */
    operation = 4;
    display = platform_display(0x3FF1, NULL, NULL);
    error = api->query.get_error();
    if (error != EGL_SUCCESS) {
        keep_lease = display != EGL_NO_DISPLAY;
        display = EGL_NO_DISPLAY;
        goto done;
    }
    if (display == EGL_NO_DISPLAY || cancelled()) goto done;
    operation = 5;
    unsigned int initialized = api->initialize(display, &major, &minor);
    error = api->query.get_error();
    if (!initialized || error != EGL_SUCCESS || cancelled()) goto done;
    operation = 6;
    const char *extensions = api->query.query_string(display, EGL_EXTENSIONS);
    error = api->query.get_error();
    if (!extensions || error != EGL_SUCCESS || cancelled()) goto done;
    if (extension(extensions, "EGL_KHR_no_config_context")) flags |= 1;
    if (extension(extensions, "EGL_KHR_surfaceless_context")) flags |= 2;
    if (extension(extensions, "EGL_KHR_image_base")) flags |= 4;
    if (extension(extensions, "EGL_KHR_create_context")) flags |= 8;
    if (major < 1 || major > 16 || minor < 0 || minor > 16) goto done;
    result = DFB_OK;
    if (api->exercise) {
        if ((flags & 15) != 15) { result = DFB_FAILURE; goto done; }
        int cleaned = 0;
        operation = 10;
        result = api->exercise(display, info, cancelled, &cleaned);
        if (!cleaned) keep_lease = 1;
    }
done:
    if (display != EGL_NO_DISPLAY) {
        unsigned int terminated = api->terminate(display);
        EGLint cleanup_error = api->query.get_error();
        if (!terminated || cleanup_error != EGL_SUCCESS) {
            if (result == DFB_OK) operation = 7;
            if (error == EGL_SUCCESS) error = cleanup_error;
            result = DFB_FAILURE;
            keep_lease = 1;
        }
    }
    /* Unverified EGL teardown must not invalidate callbacks' native interfaces.
       Retain the extra root/layer lease until process exit on that failure. */
    if (layer && !keep_lease) {
        DFBResult released = layer->Release(layer);
        if (result == DFB_OK && released != DFB_OK) { result = released; operation = 8; }
        if (released != DFB_OK) keep_lease = 1;
    }
    if (root_retained && !keep_lease) {
        DFBResult released = dfb->Release(dfb);
        if (result == DFB_OK && released != DFB_OK) { result = released; operation = 9; }
    }
    if (cancelled()) result = DFB_FAILURE;
    info(INFO_EGL_CLIENT_FLAGS, client_flags, PROBE_DISPLAY_EGL);
    info(INFO_EGL_OPERATION, operation, PROBE_DISPLAY_EGL);
    info(INFO_EGL_MAJOR, major < 0 ? 0 : (unsigned int)major, PROBE_DISPLAY_EGL);
    info(INFO_EGL_MINOR, minor < 0 ? 0 : (unsigned int)minor, PROBE_DISPLAY_EGL);
    info(INFO_EGL_DISPLAY_FLAGS, flags, PROBE_DISPLAY_EGL);
    info(INFO_EGL_DISPLAY_ERROR, (unsigned int)error, PROBE_DISPLAY_EGL);
    report(PROBE_EGL_DISPLAY_DONE, result, PROBE_DISPLAY_EGL);
    return result;
}

#ifndef ALVIDAA_NATIVE_TEST
#include <dlfcn.h>
#ifdef ALVIDAA_EGL_FBO
#include "egl-fbo.h"
#endif
DFBResult alvidaa_load_egl_display(IDirectFB *dfb, probe_reporter report,
                                 probe_info_reporter info, int (*cancelled)(void))
{
    void *library = dlopen("/vendor/lib/libEGL.so", RTLD_NOW | RTLD_GLOBAL);
    struct egl_display_api api = {0};
#ifdef ALVIDAA_EGL_FBO
    api.exercise = alvidaa_egl_fbo;
#endif
    if (library) {
        api.query.query_string = (const char *(EGLAPIENTRY *)(EGLDisplay, EGLint))dlsym(library, "eglQueryString");
        api.query.get_error = (EGLint (EGLAPIENTRY *)(void))dlsym(library, "eglGetError");
        api.query.get_proc_address = (egl_query_proc (EGLAPIENTRY *)(const char *))dlsym(library, "eglGetProcAddress");
        api.initialize = (unsigned int (EGLAPIENTRY *)(EGLDisplay, EGLint *, EGLint *))dlsym(library, "eglInitialize");
        api.terminate = (unsigned int (EGLAPIENTRY *)(EGLDisplay))dlsym(library, "eglTerminate");
        /* Resolve the extension entrypoint only after querying client extensions. */
    }
    /* Vendor code may retain thread callbacks; do not dlclose before process exit. */
    return alvidaa_egl_display(dfb, &api, report, info, cancelled);
}
#endif
