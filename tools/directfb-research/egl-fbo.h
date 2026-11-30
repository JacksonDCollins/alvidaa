#ifndef ALVIDAA_EGL_FBO_H
#define ALVIDAA_EGL_FBO_H
#include "native-probe.h"
DFBResult alvidaa_egl_fbo(void *display, probe_info_reporter, int (*cancelled)(void), int *cleanup_verified);
#ifdef ALVIDAA_FBO_HOST_TEST
void alvidaa_fbo_test_fail_at(unsigned int);
#endif
#endif
