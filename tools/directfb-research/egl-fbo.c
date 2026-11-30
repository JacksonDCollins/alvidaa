#include "egl-fbo.h"
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <dlfcn.h>
#include <string.h>

#define EGL_FUNCTIONS(X) \
 X(EGLint, GetError, (void)) \
 X(EGLBoolean, BindAPI, (EGLenum)) \
 X(EGLContext, CreateContext, (EGLDisplay, EGLConfig, EGLContext, const EGLint *)) \
 X(EGLBoolean, MakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext)) \
 X(EGLBoolean, DestroyContext, (EGLDisplay, EGLContext))
#define GL_FUNCTIONS(X) \
 X(GLenum, GetError, (void)) \
 X(void, GetIntegerv, (GLenum, GLint *)) \
 X(void, GenTextures, (GLsizei, GLuint *)) \
 X(void, BindTexture, (GLenum, GLuint)) \
 X(void, TexParameteri, (GLenum, GLenum, GLint)) \
 X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
 X(void, GenFramebuffers, (GLsizei, GLuint *)) \
 X(void, BindFramebuffer, (GLenum, GLuint)) \
 X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
 X(GLenum, CheckFramebufferStatus, (GLenum)) \
 X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
 X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
 X(void, Clear, (GLbitfield)) \
 X(void, Enable, (GLenum)) \
 X(void, Disable, (GLenum)) \
 X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
 X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
 X(void, DeleteFramebuffers, (GLsizei, const GLuint *)) \
 X(void, DeleteTextures, (GLsizei, const GLuint *)) \
 X(GLuint, CreateShader, (GLenum)) \
 X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
 X(void, CompileShader, (GLuint)) \
 X(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
 X(GLuint, CreateProgram, (void)) \
 X(void, AttachShader, (GLuint, GLuint)) \
 X(void, LinkProgram, (GLuint)) \
 X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
 X(void, UseProgram, (GLuint)) \
 X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
 X(void, DeleteProgram, (GLuint)) \
 X(void, DeleteShader, (GLuint))
#define EDECL(ret, name, args) ret (EGLAPIENTRY *name) args;
#define GDECL(ret, name, args) ret (GL_APIENTRY *name) args;
struct egl_functions { EGL_FUNCTIONS(EDECL) };
struct gl_functions { GL_FUNCTIONS(GDECL) };
#undef EDECL
#undef GDECL
#ifdef ALVIDAA_FBO_HOST_TEST
static unsigned int fail_at;
void alvidaa_fbo_test_fail_at(unsigned int operation) { fail_at = operation; }
static int fault(unsigned int operation) { return operation == fail_at; }
#else
static int fault(unsigned int operation) { (void)operation; return 0; }
#endif

DFBResult alvidaa_egl_fbo(void *display, probe_info_reporter info,
                         int (*cancelled)(void), int *cleanup_verified)
{
    struct egl_functions e = {0};
    struct gl_functions g = {0};
    EGLContext context = EGL_NO_CONTEXT;
    GLuint texture = 0, framebuffer = 0, vertex = 0, fragment = 0, program = 0;
    unsigned int flags = 0, operation = 0, version = 0;
    int current = 0;
    DFBResult result = DFB_FAILURE;
    *cleanup_verified = 1;
#ifdef ALVIDAA_FBO_HOST_TEST
    void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    void *gles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_GLOBAL);
#else
    void *egl = dlopen("/vendor/lib/libEGL.so", RTLD_NOW | RTLD_GLOBAL);
    void *gles = dlopen("/vendor/lib/libGLESv2.so", RTLD_NOW | RTLD_GLOBAL);
#endif
    if (!egl || !gles || cancelled()) goto done;
#define ELOAD(ret, name, args) e.name = (ret (EGLAPIENTRY *) args)dlsym(egl, "egl" #name); if (!e.name) goto done;
#define GLOAD(ret, name, args) g.name = (ret (GL_APIENTRY *) args)dlsym(gles, "gl" #name); if (!g.name) goto done;
    EGL_FUNCTIONS(ELOAD)
    GL_FUNCTIONS(GLOAD)
#undef ELOAD
#undef GLOAD
#define STOP(n) do { operation = (n); if (cancelled() || fault(n)) goto done; } while (0)
#define GL_OK() do { if (g.GetError() != GL_NO_ERROR || cancelled()) goto done; } while (0)
    STOP(1);
    (void)e.GetError();
    EGLBoolean ok = e.BindAPI(EGL_OPENGL_ES_API);
    EGLint egl_error = e.GetError();
    if (!ok || egl_error != EGL_SUCCESS) goto done;
    STOP(2);
    /* Probe GLES 3.1 without a config or window surface. */
    const EGLint attributes[] = {0x3098, 3, 0x30FB, 1, EGL_NONE};
    context = e.CreateContext(display, (EGLConfig)0, EGL_NO_CONTEXT, attributes);
    egl_error = e.GetError();
    if (egl_error != EGL_SUCCESS) {
        if (context != EGL_NO_CONTEXT) *cleanup_verified = 0;
        context = EGL_NO_CONTEXT; // Do not use an output returned with an error.
        goto done;
    }
    if (context == EGL_NO_CONTEXT) goto done;
    flags |= 1;
    STOP(3);
    ok = e.MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context);
    egl_error = e.GetError();
    current = ok != 0;
    if (!ok || egl_error != EGL_SUCCESS) goto done;
    STOP(4);
    GLint major = 0, minor = 0;
    g.GetIntegerv(0x821B, &major); g.GetIntegerv(0x821C, &minor); GL_OK();
    if (major != 3 || minor < 1 || minor > 99) goto done;
    version = (unsigned int)(major * 100 + minor);
    STOP(5);
    g.GenTextures(1, &texture); GL_OK(); if (!texture) goto done;
    g.BindTexture(GL_TEXTURE_2D, texture);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    g.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    g.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); GL_OK();
    STOP(6);
    g.GenFramebuffers(1, &framebuffer); GL_OK(); if (!framebuffer) goto done;
    g.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    g.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (g.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) goto done;
    GL_OK(); flags |= 2;
    STOP(7);
    const GLchar *vs = "#version 310 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);}";
    const GLchar *fs = "#version 310 es\nprecision highp float;out vec4 color;void main(){color=vec4(1,0,0,1);}";
    GLint compiled = 0;
    vertex = g.CreateShader(GL_VERTEX_SHADER); GL_OK(); if (!vertex) goto done;
    g.ShaderSource(vertex, 1, &vs, NULL); g.CompileShader(vertex);
    g.GetShaderiv(vertex, GL_COMPILE_STATUS, &compiled); GL_OK(); if (!compiled) goto done;
    STOP(8);
    fragment = g.CreateShader(GL_FRAGMENT_SHADER); GL_OK(); if (!fragment) goto done;
    g.ShaderSource(fragment, 1, &fs, NULL); g.CompileShader(fragment);
    g.GetShaderiv(fragment, GL_COMPILE_STATUS, &compiled); GL_OK(); if (!compiled) goto done;
    STOP(9);
    program = g.CreateProgram(); GL_OK(); if (!program) goto done;
    g.AttachShader(program, vertex); g.AttachShader(program, fragment); g.LinkProgram(program);
    g.GetProgramiv(program, GL_LINK_STATUS, &compiled); GL_OK(); if (!compiled) goto done;
    flags |= 32;
    STOP(10);
    g.Viewport(0, 0, 2, 2); g.Disable(GL_DITHER);
    g.ClearColor(0, 1, 0, 1); g.Clear(GL_COLOR_BUFFER_BIT);
    g.UseProgram(program); g.DrawArrays(GL_TRIANGLES, 0, 3);
    g.Enable(GL_SCISSOR_TEST); g.Scissor(0, 0, 2, 1);
    g.ClearColor(0, 0, 1, 1); g.Clear(GL_COLOR_BUFFER_BIT); g.Disable(GL_SCISSOR_TEST); GL_OK();
    STOP(11);
    unsigned char pixels[16] = {0};
    const unsigned char expected[16] = {0,0,255,255, 0,0,255,255, 255,0,0,255, 255,0,0,255};
    g.ReadPixels(0, 0, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE, pixels); GL_OK();
    if (memcmp(pixels, expected, sizeof(pixels))) goto done;
    flags |= 4;
    result = DFB_OK;
done:
    if (current) {
        if (program) { g.UseProgram(0); g.DeleteProgram(program); }
        if (vertex) g.DeleteShader(vertex);
        if (fragment) g.DeleteShader(fragment);
        if (framebuffer) g.DeleteFramebuffers(1, &framebuffer);
        if (texture) g.DeleteTextures(1, &texture);
        if (g.GetError() != GL_NO_ERROR) { result = DFB_FAILURE; operation = 12; }
        EGLBoolean unbound = e.MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        EGLint unbind_error = e.GetError();
        if (!unbound || unbind_error != EGL_SUCCESS || fault(13)) {
            *cleanup_verified = 0; result = DFB_FAILURE; operation = 13;
        } else { current = 0; flags |= 8; }
    }
    if (context != EGL_NO_CONTEXT && !current) {
        EGLBoolean destroyed = e.DestroyContext(display, context);
        EGLint destroy_error = e.GetError();
        if (!destroyed || destroy_error != EGL_SUCCESS || fault(14)) {
            *cleanup_verified = 0; result = DFB_FAILURE; operation = 14;
        } else flags |= 16;
    }
    if (cancelled()) result = DFB_FAILURE;
    info(INFO_EGL_FBO_FLAGS, flags, PROBE_DISPLAY_EGL);
    info(INFO_EGL_GL_VERSION, version, PROBE_DISPLAY_EGL);
    info(INFO_EGL_FBO_OPERATION, operation, PROBE_DISPLAY_EGL);
    /* Keep loaded driver code mapped, including on error; the process is bounded. */
    return result;
#undef STOP
#undef GL_OK
}
