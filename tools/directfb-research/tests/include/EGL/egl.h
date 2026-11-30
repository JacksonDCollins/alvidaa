/* Test-only standard EGL API subset; not a vendor ABI header. */
#ifndef ALVIDAA_TEST_EGL_H
#define ALVIDAA_TEST_EGL_H
#define EGLAPIENTRY
typedef void *EGLDisplay;
typedef int EGLint;
#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_EXTENSIONS 0x3055
#define EGL_SUCCESS 0x3000
#define EGL_BAD_DISPLAY 0x3008
#endif
