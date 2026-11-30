#include "egl-query.h"
#include <stddef.h>
#include <string.h>

static int extension(const char *text, size_t size, const char *name)
{
    const size_t length = strlen(name);
    for (size_t start = 0; start < size;) {
        while (start < size && text[start] == ' ') ++start;
        size_t end = start;
        while (end < size && text[end] != ' ') ++end;
        if (end - start == length && memcmp(text + start, name, length) == 0) return 1;
        start = end;
    }
    return 0;
}

int alvidaa_egl_query(const struct egl_query_api *api, probe_reporter report,
                     probe_info_reporter info, int (*cancelled)(void))
{
    /* This mode collects capabilities, not an EGL initialization/rendering pass. */
    const enum probe_mode mode = PROBE_QUERY_EGL;
    if (!api || !api->query_string || !api->get_error || !api->get_proc_address || cancelled())
        goto failed;
    (void)api->get_error(); /* Clear this thread's prior error before the query. */
    if (cancelled()) goto failed;
    const char *text = api->query_string(EGL_NO_DISPLAY, EGL_EXTENSIONS);
    const EGLint error = api->get_error();
    size_t length = 0;
    if (text) {
        while (length < 16384 && text[length]) ++length;
        if (length == 16384) goto failed;
    }
    if (cancelled()) goto failed;
    unsigned flags = 0;
    if (text && error == EGL_SUCCESS) {
        if (extension(text, length, "EGL_EXT_client_extensions")) flags |= 1;
        if (extension(text, length, "EGL_EXT_platform_base")) flags |= 2;
        if (extension(text, length, "EGL_MST_platform_directfb")) flags |= 4;
    }
    if (api->get_proc_address("eglGetPlatformDisplayEXT")) flags |= 8;
    if (cancelled()) goto failed;
    info(INFO_EGL_CLIENT_FLAGS, flags, mode);
    info(INFO_EGL_QUERY_ERROR, (unsigned)error, mode);
    info(INFO_EGL_QUERY_NULL, text == NULL, mode);
    info(INFO_EGL_EXTENSION_LENGTH, (unsigned)length, mode);
    if (cancelled()) goto failed;
    report(PROBE_EGL_QUERY_DONE, DFB_OK, mode);
    report(PROBE_COMPLETE, DFB_OK, mode);
    return 0;
failed:
    report(PROBE_FAILED, DFB_FAILURE, mode);
    return 1;
}

#ifndef ALVIDAA_NATIVE_TEST
#include <dlfcn.h>
int alvidaa_load_egl_query(probe_reporter report, probe_info_reporter info, int (*cancelled)(void))
{
    /* Keep vendor code mapped through exit; do not create a display/context/window. */
    void *library = dlopen("/vendor/lib/libEGL.so", RTLD_NOW | RTLD_GLOBAL);
    if (!library) { report(PROBE_FAILED, DFB_FAILURE, PROBE_QUERY_EGL); return 1; }
    const struct egl_query_api api = {
        .query_string = (const char *(EGLAPIENTRY *)(EGLDisplay, EGLint))dlsym(library, "eglQueryString"),
        .get_error = (EGLint (EGLAPIENTRY *)(void))dlsym(library, "eglGetError"),
        .get_proc_address = (egl_query_proc (EGLAPIENTRY *)(const char *))dlsym(library, "eglGetProcAddress"),
    };
    return alvidaa_egl_query(&api, report, info, cancelled);
}
#endif
