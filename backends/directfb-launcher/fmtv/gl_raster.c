/* SPDX-License-Identifier: MIT
 * GLES 3.0/3.1 surfaceless-EGL FBO backend for fmtv/raster.c. Frames are read back into the
 * raster's pixels, or (direct presentation) composited from the FBO onto an EGL window surface.
 */
#include "gl_raster.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>

#define WIDTH 1920
#define HEIGHT 1080

#define ATLAS_W 2048u
#define ATLAS_H 1024u

#define MAX_BATCH_QUADS 1024u
#define RECT_FLOATS 15u
#define TEXT_FLOATS 8u
#define IMG_FLOATS 4u
#define VBO_MAX_FLOATS (MAX_BATCH_QUADS * 4u * RECT_FLOATS)

#define MAX_GL_TEX_BYTES (24u * 1024u * 1024u)
#define MAX_GL_TEX_ENTRIES 64u
#define TEX_BUCKETS 128u

#define MAX_GL_GLYPH_ENTRIES 2048u
#define GLYPH_BUCKETS 4096u

/* Minimal inline EGL/GLES3 types and numeric constants (no system GL headers). */

typedef unsigned int EGLBoolean;
typedef unsigned int EGLenum;
typedef int32_t EGLint;
typedef void *EGLDisplay;
typedef void *EGLConfig;
typedef void *EGLSurface;
typedef void *EGLContext;
typedef void (*EGLFunc)(void);

#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_NO_CONTEXT ((EGLContext)0)
#define EGL_NO_SURFACE ((EGLSurface)0)
#define EGL_TRUE 1u
#define EGL_SUCCESS 0x3000
#define EGL_ALPHA_SIZE 0x3021
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_CONFIG_ID 0x3028
#define EGL_SURFACE_TYPE 0x3033
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_HEIGHT 0x3056
#define EGL_WIDTH 0x3057
#define EGL_SWAP_BEHAVIOR 0x3093
#define EGL_BUFFER_AGE_EXT 0x313D
#define EGL_MIN_SWAP_INTERVAL 0x303B
#define EGL_MAX_SWAP_INTERVAL 0x303C
#define EGL_PBUFFER_BIT 0x0001
#define EGL_WINDOW_BIT 0x0004
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_NONE 0x3038
#define EGL_EXTENSIONS 0x3055
#define EGL_OPENGL_ES_API 0x30A0u
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_MST_PLATFORM_DIRECTFB 0x3FF1u
#define EGL_MESA_PLATFORM_SURFACELESS 0x31DDu

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef unsigned int GLuint;
typedef int GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef intptr_t GLintptr;
typedef ssize_t GLsizeiptr;

#define GL_NO_ERROR 0u
#define GL_FALSE 0u
#define GL_ZERO 0u
#define GL_ONE 1u
#define GL_ONE_MINUS_SRC_ALPHA 0x0303u
#define GL_TRIANGLES 0x0004u
#define GL_CULL_FACE 0x0B44u
#define GL_DEPTH_TEST 0x0B71u
#define GL_STENCIL_TEST 0x0B90u
#define GL_DITHER 0x0BD0u
#define GL_BLEND 0x0BE2u
#define GL_SCISSOR_TEST 0x0C11u
#define GL_PACK_ROW_LENGTH 0x0D02u
#define GL_PACK_ALIGNMENT 0x0D05u
#define GL_UNPACK_ROW_LENGTH 0x0CF2u
#define GL_UNPACK_ALIGNMENT 0x0CF5u
#define GL_TEXTURE_2D 0x0DE1u
#define GL_BACK 0x0405u
#define GL_UNSIGNED_BYTE 0x1401u
#define GL_UNSIGNED_SHORT 0x1403u
#define GL_FLOAT 0x1406u
#define GL_RED 0x1903u
#define GL_RGBA 0x1908u
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800u
#define GL_TEXTURE_MIN_FILTER 0x2801u
#define GL_TEXTURE_WRAP_S 0x2802u
#define GL_TEXTURE_WRAP_T 0x2803u
#define GL_COLOR_BUFFER_BIT 0x00004000u
#define GL_RGBA8 0x8058u
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MAJOR_VERSION 0x821Bu
#define GL_MINOR_VERSION 0x821Cu
#define GL_R8 0x8229u
#define GL_TEXTURE0 0x84C0u
#define GL_ARRAY_BUFFER 0x8892u
#define GL_ELEMENT_ARRAY_BUFFER 0x8893u
#define GL_STREAM_DRAW 0x88E0u
#define GL_STATIC_DRAW 0x88E4u
#define GL_FRAGMENT_SHADER 0x8B30u
#define GL_VERTEX_SHADER 0x8B31u
#define GL_COMPILE_STATUS 0x8B81u
#define GL_LINK_STATUS 0x8B82u
#define GL_COLOR_ATTACHMENT0 0x8CE0u
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5u
#define GL_FRAMEBUFFER 0x8D40u

struct egl_api {
 EGLint (*GetError)(void);
 const char *(*QueryString)(EGLDisplay dpy, EGLint name);
 EGLFunc (*GetProcAddress)(const char *procname);
 EGLBoolean (*Initialize)(EGLDisplay dpy, EGLint *major, EGLint *minor);
 EGLBoolean (*Terminate)(EGLDisplay dpy);
 EGLBoolean (*BindAPI)(EGLenum api);
 EGLContext (*CreateContext)(EGLDisplay dpy, EGLConfig config, EGLContext share_context, const EGLint *attrib_list);
 EGLBoolean (*DestroyContext)(EGLDisplay dpy, EGLContext ctx);
 EGLBoolean (*MakeCurrent)(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx);
 EGLContext (*GetCurrentContext)(void);
 EGLDisplay (*GetPlatformDisplayEXT)(EGLenum platform, void *native_display, const EGLint *attrib_list);
 /* Direct presentation only; loaded optionally so the offscreen path never depends on them. */
 EGLBoolean (*ChooseConfig)(EGLDisplay dpy, const EGLint *attrib_list, EGLConfig *configs, EGLint config_size, EGLint *num_config);
 EGLBoolean (*GetConfigAttrib)(EGLDisplay dpy, EGLConfig config, EGLint attribute, EGLint *value);
 EGLSurface (*CreateWindowSurface)(EGLDisplay dpy, EGLConfig config, void *win, const EGLint *attrib_list);
 EGLSurface (*CreatePbufferSurface)(EGLDisplay dpy, EGLConfig config, const EGLint *attrib_list);
 EGLBoolean (*DestroySurface)(EGLDisplay dpy, EGLSurface surface);
 EGLBoolean (*QuerySurface)(EGLDisplay dpy, EGLSurface surface, EGLint attribute, EGLint *value);
 EGLBoolean (*SwapBuffers)(EGLDisplay dpy, EGLSurface surface);
 EGLBoolean (*SwapInterval)(EGLDisplay dpy, EGLint interval);
};

struct gl_api {
 GLenum (*GetError)(void);
 void (*GetIntegerv)(GLenum pname, GLint *data);
 void (*Enable)(GLenum cap);
 void (*Disable)(GLenum cap);
 void (*Viewport)(GLint x, GLint y, GLsizei width, GLsizei height);
 void (*Scissor)(GLint x, GLint y, GLsizei width, GLsizei height);
 void (*ClearColor)(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
 void (*Clear)(GLbitfield mask);
 void (*BlendFuncSeparate)(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
 void (*PixelStorei)(GLenum pname, GLint param);
 void (*ReadPixels)(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels);
 void (*GenTextures)(GLsizei n, GLuint *textures);
 void (*DeleteTextures)(GLsizei n, const GLuint *textures);
 void (*BindTexture)(GLenum target, GLuint texture);
 void (*ActiveTexture)(GLenum texture);
 void (*TexParameteri)(GLenum target, GLenum pname, GLint param);
 void (*TexImage2D)(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *pixels);
 void (*TexSubImage2D)(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels);
 void (*GenFramebuffers)(GLsizei n, GLuint *framebuffers);
 void (*DeleteFramebuffers)(GLsizei n, const GLuint *framebuffers);
 void (*BindFramebuffer)(GLenum target, GLuint framebuffer);
 void (*FramebufferTexture2D)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
 GLenum (*CheckFramebufferStatus)(GLenum target);
 GLuint (*CreateShader)(GLenum type);
 void (*DeleteShader)(GLuint shader);
 void (*ShaderSource)(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length);
 void (*CompileShader)(GLuint shader);
 void (*Finish)(void);
 void (*GetShaderiv)(GLuint shader, GLenum pname, GLint *params);
 GLuint (*CreateProgram)(void);
 void (*DeleteProgram)(GLuint program);
 void (*AttachShader)(GLuint program, GLuint shader);
 void (*LinkProgram)(GLuint program);
 void (*GetProgramiv)(GLuint program, GLenum pname, GLint *params);
 void (*UseProgram)(GLuint program);
 GLint (*GetUniformLocation)(GLuint program, const GLchar *name);
 GLint (*GetAttribLocation)(GLuint program, const GLchar *name);
 void (*Uniform1i)(GLint location, GLint v0);
 void (*Uniform1f)(GLint location, GLfloat v0);
 void (*Uniform4f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
 void (*GenVertexArrays)(GLsizei n, GLuint *arrays);
 void (*DeleteVertexArrays)(GLsizei n, const GLuint *arrays);
 void (*BindVertexArray)(GLuint array);
 void (*GenBuffers)(GLsizei n, GLuint *buffers);
 void (*DeleteBuffers)(GLsizei n, const GLuint *buffers);
 void (*BindBuffer)(GLenum target, GLuint buffer);
 void (*BufferData)(GLenum target, GLsizeiptr size, const void *data, GLenum usage);
 void (*BufferSubData)(GLenum target, GLintptr offset, GLsizeiptr size, const void *data);
 void (*EnableVertexAttribArray)(GLuint index);
 void (*VertexAttribPointer)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);
 void (*DrawElements)(GLenum mode, GLsizei count, GLenum type, const void *indices);
 /* Optional, direct presentation. */
 void (*DrawArrays)(GLenum mode, GLint first, GLsizei count);
 void (*DrawBuffers)(GLsizei n, const GLenum *bufs);
 void (*ReadBuffer)(GLenum src);
};

static pthread_mutex_t g_egl_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_loader_tried = 0;
static int g_loader_ok = 0;
static void *g_lib_egl = NULL;
static void *g_lib_gles = NULL;
static struct egl_api g_egl;
static struct gl_api g_gl;
static EGLDisplay g_egl_display = EGL_NO_DISPLAY;
static unsigned g_egl_refs = 0;
static EGLenum g_egl_platform = 0;

struct gl_tex_entry {
 struct gl_tex_entry *prev, *next, *hnext;
 uint64_t hash;
 char name[90];
 int is_photo;
 struct fmtv_gl_photo_sig psig;
 uint32_t sw, sh;
 int opaque;
 size_t bytes;
 GLuint tex;
};

struct gl_glyph_entry {
 struct gl_glyph_entry *prev, *next, *hnext;
 uint64_t hash;
 uint8_t font;
 uint32_t size, eff_weight, glyph_id;
 int16_t left, top;
 uint16_t width, rows;
 uint16_t ax, ay;
};

enum batch_kind {
 BATCH_NONE = 0,
 BATCH_RECT = 1,
 BATCH_TEXT = 2
};

struct fmtv_gl {
 void *cb_ctx;
 unsigned axes_mask;
 fmtv_gl_load_fra1_fn load_fra1;
 fmtv_gl_render_glyph_fn render_glyph;

 int initialized;
 int failed;
 int fail_next;

 EGLDisplay dpy;
 EGLContext ctx;

 GLuint fbo;
 GLuint fbo_tex;
 GLuint atlas_tex;
 GLuint active_tex0;

 GLuint prog_rect;
 GLuint prog_text;
 GLuint prog_img;

 GLint u_text_atlas;
 GLint u_img_tex;
 GLint u_img_rect;
 GLint u_img_radius;
 GLint u_img_mode;
 GLint u_img_tint;

 GLuint vao_rect;
 GLuint vao_text;
 GLuint vao_img;
 GLuint vbo;
 GLuint ibo;

 enum batch_kind batch_mode;
 unsigned batch_stride_floats;
 unsigned batch_quads;
 float vbo_buf[VBO_MAX_FLOATS];

 uint16_t shelf_x;
 uint16_t shelf_y;
 uint16_t shelf_h;
 unsigned atlas_gen;

 struct gl_tex_entry *tex_head, *tex_tail, *tex_buckets[TEX_BUCKETS];
 size_t tex_bytes;
 unsigned tex_entries;

 struct gl_glyph_entry *glyph_head, *glyph_tail, *glyph_buckets[GLYPH_BUCKETS];
 unsigned glyph_entries;

 unsigned frames_gpu;
 unsigned last_draw_calls;
 unsigned last_readback_calls;
 size_t last_readback_bytes;

 /* Direct presentation: window surface, its composite program and what it reported. */
 EGLSurface win;
 GLuint prog_blit;
 GLuint vao_blit;
 struct fmtv_gl_window_info win_info;
 unsigned swaps;
 int test_fail_direct;
 struct fmtv_gl_timing tm;
 int first_present_seen;
};

/* ---- Helpers ---- */

static int ascii_ieq(const char *a, const char *b) {
 if (!a || !b) return 0;
 while (*a && *b) {
  unsigned char ca = (unsigned char)*a++;
  unsigned char cb = (unsigned char)*b++;
  if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
  if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
  if (ca != cb) return 0;
 }
 return *a == *b;
}

/* Last init stage entered; on failure it names the stage that failed. */
static const char *g_step = "none";
static unsigned g_err; /* EGL or GL error recorded with the failing step */
static int g_gl_major, g_gl_minor;

static uint64_t tm_now(void) {
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC, &t);
 return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

/* ALVIDAA_GPU_SWAP_INTERVAL=0..9; unset or anything else leaves the driver default untouched. */
static int env_swap_interval(void) {
 const char *v = getenv("ALVIDAA_GPU_SWAP_INTERVAL");
 return v && v[0] >= '0' && v[0] <= '9' && !v[1] ? v[0] - '0' : -1;
}

int fmtv_gl_env_disabled(void) {
 const char *v = getenv("ALVIDAA_GPU");
 if (!v || !*v) return 0;
 return ascii_ieq(v, "0") || ascii_ieq(v, "off") ||
        ascii_ieq(v, "false") || ascii_ieq(v, "cpu");
}

int fmtv_gl_env_direct(void) {
 return ascii_ieq(getenv("ALVIDAA_GPU"), "direct");
}

static int has_ext(const char *exts, const char *name) {
 if (!exts || !name) return 0;
 size_t nlen = strlen(name);
 const char *p = exts;
 while (*p) {
  while (*p == ' ') p++;
  if (!*p) break;
  const char *end = p;
  while (*end && *end != ' ') end++;
  if ((size_t)(end - p) == nlen && memcmp(p, name, nlen) == 0) return 1;
  p = end;
 }
 return 0;
}

static uint64_t fnv1a_init(void) { return 14695981039346656037ULL; }

static uint64_t fnv1a_add(uint64_t h, const void *data, size_t len) {
 const unsigned char *p = (const unsigned char *)data;
 for (size_t i = 0; i < len; i++) {
  h ^= (uint64_t)p[i];
  h *= 1099511628211ULL;
 }
 return h;
}

static uint64_t hash_tex_key(const char *name, int is_photo) {
 uint64_t h = fnv1a_init();
 h = fnv1a_add(h, name, strlen(name) + 1);
 h = fnv1a_add(h, &is_photo, sizeof is_photo);
 return h;
}

static uint64_t hash_glyph_key(uint8_t font, uint32_t size, uint32_t eff_weight, uint32_t glyph_id) {
 uint64_t h = fnv1a_init();
 h = fnv1a_add(h, &font, sizeof font);
 h = fnv1a_add(h, &size, sizeof size);
 h = fnv1a_add(h, &eff_weight, sizeof eff_weight);
 h = fnv1a_add(h, &glyph_id, sizeof glyph_id);
 return h;
}

static int gl_psig_equal(const struct fmtv_gl_photo_sig *a, const struct fmtv_gl_photo_sig *b) {
 if (a->images_gen != b->images_gen || a->valid != b->valid) return 0;
 if (!a->valid) return 1;
 return a->dev == b->dev && a->ino == b->ino && a->size == b->size &&
        a->mtime_sec == b->mtime_sec && a->mtime_nsec == b->mtime_nsec &&
        a->ctime_sec == b->ctime_sec && a->ctime_nsec == b->ctime_nsec;
}

#define GL_LRU_TOUCH(head, tail, e) do { \
 if ((e) != (head)) { \
  if ((e)->prev) (e)->prev->next = (e)->next; \
  if ((e)->next) (e)->next->prev = (e)->prev; \
  if ((e) == (tail)) (tail) = (e)->prev; \
  (e)->prev = NULL; \
  (e)->next = (head); \
  if (head) (head)->prev = (e); \
  (head) = (e); \
  if (!(tail)) (tail) = (e); \
 } \
} while (0)

#define GL_LRU_PUSH_HEAD(head, tail, e) do { \
 (e)->prev = NULL; \
 (e)->next = (head); \
 if (head) (head)->prev = (e); \
 (head) = (e); \
 if (!(tail)) (tail) = (e); \
} while (0)

#define GL_LRU_UNLINK(head, tail, e) do { \
 if ((e)->prev) (e)->prev->next = (e)->next; else (head) = (e)->next; \
 if ((e)->next) (e)->next->prev = (e)->prev; else (tail) = (e)->prev; \
} while (0)

/* ---- Dynamic EGL/GLES3 Loading ---- */

static int load_egl_sym(void *lib, const char *name, void *out_fn, size_t fn_size) {
 void *sym = dlsym(lib, name);
 if (!sym && g_egl.GetProcAddress) {
  EGLFunc efn = g_egl.GetProcAddress(name);
  if (efn) {
   memcpy(out_fn, &efn, fn_size);
   return 1;
  }
 }
 if (!sym) return 0;
 memcpy(out_fn, &sym, fn_size);
 return 1;
}

static int load_gl_sym(void *lib, const char *name, void *out_fn, size_t fn_size) {
 void *sym = dlsym(lib, name);
 if (sym) {
  memcpy(out_fn, &sym, fn_size);
  return 1;
 }
 if (g_egl.GetProcAddress) {
  EGLFunc efn = g_egl.GetProcAddress(name);
  if (efn) {
   memcpy(out_fn, &efn, fn_size);
   return 1;
  }
 }
 return 0;
}

static int load_libs_locked(void) {
 if (g_loader_tried) return g_loader_ok;
 g_loader_tried = 1;

 g_step = "dlopen";
 /* Never dlclose: vendor Mali callbacks may outlive transient tears. */
 g_lib_egl = dlopen("/vendor/lib/libEGL.so", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_egl) g_lib_egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
 g_lib_gles = dlopen("/vendor/lib/libGLESv2.so", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_gles) g_lib_gles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_egl || !g_lib_gles) return 0;

#define LOAD_EGL(field, symname) \
 if (!load_egl_sym(g_lib_egl, symname, &g_egl.field, sizeof g_egl.field)) return 0

 g_step = "egl-symbols";
 LOAD_EGL(GetProcAddress, "eglGetProcAddress");
 LOAD_EGL(GetError, "eglGetError");
 LOAD_EGL(QueryString, "eglQueryString");
 LOAD_EGL(Initialize, "eglInitialize");
 LOAD_EGL(Terminate, "eglTerminate");
 LOAD_EGL(BindAPI, "eglBindAPI");
 LOAD_EGL(CreateContext, "eglCreateContext");
 LOAD_EGL(DestroyContext, "eglDestroyContext");
 LOAD_EGL(MakeCurrent, "eglMakeCurrent");
 LOAD_EGL(GetCurrentContext, "eglGetCurrentContext");

 g_step = "egl-platform";
 const char *client_exts = g_egl.QueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
 if (!has_ext(client_exts, "EGL_EXT_platform_base")) return 0;
 if (has_ext(client_exts, "EGL_MST_platform_directfb")) {
  g_egl_platform = EGL_MST_PLATFORM_DIRECTFB;
 } else if (has_ext(client_exts, "EGL_MESA_platform_surfaceless")) {
  g_egl_platform = EGL_MESA_PLATFORM_SURFACELESS;
 } else {
  return 0;
 }

 if (g_egl.GetProcAddress) {
  EGLFunc efn = g_egl.GetProcAddress("eglGetPlatformDisplayEXT");
  if (efn) memcpy(&g_egl.GetPlatformDisplayEXT, &efn, sizeof g_egl.GetPlatformDisplayEXT);
 }
 if (!g_egl.GetPlatformDisplayEXT) {
  void *sym = dlsym(g_lib_egl, "eglGetPlatformDisplayEXT");
  if (!sym) return 0;
  memcpy(&g_egl.GetPlatformDisplayEXT, &sym, sizeof g_egl.GetPlatformDisplayEXT);
 }

#define LOAD_GL(field, symname) \
 if (!load_gl_sym(g_lib_gles, symname, &g_gl.field, sizeof g_gl.field)) return 0

 g_step = "gl-symbols";
 LOAD_GL(GetError, "glGetError");
 LOAD_GL(GetIntegerv, "glGetIntegerv");
 LOAD_GL(Enable, "glEnable");
 LOAD_GL(Disable, "glDisable");
 LOAD_GL(Viewport, "glViewport");
 LOAD_GL(Scissor, "glScissor");
 LOAD_GL(ClearColor, "glClearColor");
 LOAD_GL(Clear, "glClear");
 LOAD_GL(BlendFuncSeparate, "glBlendFuncSeparate");
 LOAD_GL(PixelStorei, "glPixelStorei");
 LOAD_GL(ReadPixels, "glReadPixels");
 LOAD_GL(GenTextures, "glGenTextures");
 LOAD_GL(DeleteTextures, "glDeleteTextures");
 LOAD_GL(BindTexture, "glBindTexture");
 LOAD_GL(ActiveTexture, "glActiveTexture");
 LOAD_GL(TexParameteri, "glTexParameteri");
 LOAD_GL(TexImage2D, "glTexImage2D");
 LOAD_GL(TexSubImage2D, "glTexSubImage2D");
 LOAD_GL(GenFramebuffers, "glGenFramebuffers");
 LOAD_GL(DeleteFramebuffers, "glDeleteFramebuffers");
 LOAD_GL(BindFramebuffer, "glBindFramebuffer");
 LOAD_GL(FramebufferTexture2D, "glFramebufferTexture2D");
 LOAD_GL(CheckFramebufferStatus, "glCheckFramebufferStatus");
 LOAD_GL(CreateShader, "glCreateShader");
 LOAD_GL(DeleteShader, "glDeleteShader");
 LOAD_GL(ShaderSource, "glShaderSource");
 LOAD_GL(CompileShader, "glCompileShader");
 LOAD_GL(GetShaderiv, "glGetShaderiv");
 LOAD_GL(CreateProgram, "glCreateProgram");
 LOAD_GL(DeleteProgram, "glDeleteProgram");
 LOAD_GL(AttachShader, "glAttachShader");
 LOAD_GL(LinkProgram, "glLinkProgram");
 LOAD_GL(GetProgramiv, "glGetProgramiv");
 LOAD_GL(UseProgram, "glUseProgram");
 LOAD_GL(GetUniformLocation, "glGetUniformLocation");
 LOAD_GL(GetAttribLocation, "glGetAttribLocation");
 LOAD_GL(Uniform1i, "glUniform1i");
 LOAD_GL(Uniform1f, "glUniform1f");
 LOAD_GL(Uniform4f, "glUniform4f");
 LOAD_GL(GenVertexArrays, "glGenVertexArrays");
 LOAD_GL(DeleteVertexArrays, "glDeleteVertexArrays");
 LOAD_GL(BindVertexArray, "glBindVertexArray");
 LOAD_GL(GenBuffers, "glGenBuffers");
 LOAD_GL(DeleteBuffers, "glDeleteBuffers");
 LOAD_GL(BindBuffer, "glBindBuffer");
 LOAD_GL(BufferData, "glBufferData");
 LOAD_GL(BufferSubData, "glBufferSubData");
 LOAD_GL(EnableVertexAttribArray, "glEnableVertexAttribArray");
 LOAD_GL(VertexAttribPointer, "glVertexAttribPointer");
 LOAD_GL(DrawElements, "glDrawElements");

 (void)load_egl_sym(g_lib_egl, "eglChooseConfig", &g_egl.ChooseConfig, sizeof g_egl.ChooseConfig);
 (void)load_egl_sym(g_lib_egl, "eglGetConfigAttrib", &g_egl.GetConfigAttrib, sizeof g_egl.GetConfigAttrib);
 (void)load_egl_sym(g_lib_egl, "eglCreateWindowSurface", &g_egl.CreateWindowSurface, sizeof g_egl.CreateWindowSurface);
 (void)load_egl_sym(g_lib_egl, "eglCreatePbufferSurface", &g_egl.CreatePbufferSurface, sizeof g_egl.CreatePbufferSurface);
 (void)load_egl_sym(g_lib_egl, "eglDestroySurface", &g_egl.DestroySurface, sizeof g_egl.DestroySurface);
 (void)load_egl_sym(g_lib_egl, "eglQuerySurface", &g_egl.QuerySurface, sizeof g_egl.QuerySurface);
 (void)load_egl_sym(g_lib_egl, "eglSwapBuffers", &g_egl.SwapBuffers, sizeof g_egl.SwapBuffers);
 (void)load_egl_sym(g_lib_egl, "eglSwapInterval", &g_egl.SwapInterval, sizeof g_egl.SwapInterval);
 (void)load_gl_sym(g_lib_gles, "glFinish", &g_gl.Finish, sizeof g_gl.Finish);
 (void)load_gl_sym(g_lib_gles, "glDrawArrays", &g_gl.DrawArrays, sizeof g_gl.DrawArrays);
 (void)load_gl_sym(g_lib_gles, "glDrawBuffers", &g_gl.DrawBuffers, sizeof g_gl.DrawBuffers);
 (void)load_gl_sym(g_lib_gles, "glReadBuffer", &g_gl.ReadBuffer, sizeof g_gl.ReadBuffer);

#undef LOAD_EGL
#undef LOAD_GL

 g_loader_ok = 1;
 return 1;
}

static EGLDisplay acquire_egl_display(void) {
 pthread_mutex_lock(&g_egl_mu);
 if (!load_libs_locked()) {
  pthread_mutex_unlock(&g_egl_mu);
  return EGL_NO_DISPLAY;
 }
 if (g_egl_refs == 0) {
  g_step = "egl-display";
  EGLDisplay dpy = g_egl.GetPlatformDisplayEXT(g_egl_platform, NULL, NULL);
  if (dpy == EGL_NO_DISPLAY) {
   pthread_mutex_unlock(&g_egl_mu);
   return EGL_NO_DISPLAY;
  }
  EGLint major = 0, minor = 0;
  g_step = "egl-init";
  if (g_egl.Initialize(dpy, &major, &minor) != EGL_TRUE) {
   pthread_mutex_unlock(&g_egl_mu);
   return EGL_NO_DISPLAY;
  }
  g_step = "egl-ext";
  const char *dpy_exts = g_egl.QueryString(dpy, EGL_EXTENSIONS);
  if (!has_ext(dpy_exts, "EGL_KHR_no_config_context") ||
      !has_ext(dpy_exts, "EGL_KHR_surfaceless_context")) {
   g_egl.Terminate(dpy);
   pthread_mutex_unlock(&g_egl_mu);
   return EGL_NO_DISPLAY;
  }
  g_egl_display = dpy;
  g_egl_refs = 1;
 } else {
  g_egl_refs++;
 }
 EGLDisplay out = g_egl_display;
 pthread_mutex_unlock(&g_egl_mu);
 return out;
}

static void release_egl_display(void) {
 pthread_mutex_lock(&g_egl_mu);
 if (g_egl_refs > 0) {
  g_egl_refs--;
  if (g_egl_refs == 0 && g_egl_display != EGL_NO_DISPLAY) {
   g_egl.Terminate(g_egl_display);
   g_egl_display = EGL_NO_DISPLAY;
  }
 }
 pthread_mutex_unlock(&g_egl_mu);
}

static int ensure_current(struct fmtv_gl *g) {
 if (!g || g->dpy == EGL_NO_DISPLAY || g->ctx == EGL_NO_CONTEXT) return 0;
 if (g_egl.GetCurrentContext() == g->ctx) return 1;
 return g_egl.MakeCurrent(g->dpy, g->win, g->win, g->ctx) == EGL_TRUE;
}

static int fail_egl(const char *step) {
 g_step = step;
 g_err = (unsigned)g_egl.GetError();
 return -2;
}

/* Unbind before destroying so no current context keeps the native surface in use. */
static int release_window(struct fmtv_gl *g) {
 if (g->win == EGL_NO_SURFACE) return 1;
 int ok = 1;
 if (g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, g->ctx) != EGL_TRUE) {
  ok = 0;
  fail_egl("egl-window-unbind");
  if (g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT) != EGL_TRUE)
   fail_egl("egl-window-unbind-context");
 }
 if (g_egl.DestroySurface(g->dpy, g->win) != EGL_TRUE) {
  ok = 0;
  fail_egl("egl-window-destroy");
 }
 g->win = EGL_NO_SURFACE;
 return ok;
}

/* ---- Shaders & Programs ---- */

static const char *RECT_VS =
 "#version 300 es\n"
 "precision highp float;\n"
 "in vec2 aPos;\n"
 "in vec4 aRect;\n"
 "in float aRadius;\n"
 "in vec4 aTopBGRA;\n"
 "in vec4 aBotBGRA;\n"
 "flat out vec4 vRect;\n"
 "flat out float vRadius;\n"
 "flat out vec4 vTop;\n"
 "flat out vec4 vBot;\n"
 "void main() {\n"
 " gl_Position = vec4((aPos.x / 1920.0) * 2.0 - 1.0, (aPos.y / 1080.0) * 2.0 - 1.0, 0.0, 1.0);\n"
 " vRect = aRect;\n"
 " vRadius = aRadius;\n"
 " vTop = aTopBGRA;\n"
 " vBot = aBotBGRA;\n"
 "}\n";

static const char *RECT_FS =
 "#version 300 es\n"
 "precision highp float;\n"
 "flat in vec4 vRect;\n"
 "flat in float vRadius;\n"
 "flat in vec4 vTop;\n"
 "flat in vec4 vBot;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " float i = floor(gl_FragCoord.x) - vRect.x;\n"
 " float j = floor(gl_FragCoord.y) - vRect.y;\n"
 " float w = vRect.z;\n"
 " float h = vRect.w;\n"
 " if (vRadius > 0.0 && (j < vRadius || j >= h - vRadius)) {\n"
 "  float dy = (j < vRadius) ? (vRadius - j - 0.5) : (j - (h - vRadius) + 0.5);\n"
 "  float inset = ceil(vRadius - sqrt(max(0.0, vRadius * vRadius - dy * dy)));\n"
 "  if (i < inset || i >= w - inset) discard;\n"
 " }\n"
 " float t = (h > 1.0) ? (j / (h - 1.0)) : 0.0;\n"
 " vec4 col = mix(vTop, vBot, t);\n"
 " fragColor = vec4(col.rgb * col.a, col.a);\n"
 "}\n";

static const char *TEXT_VS =
 "#version 300 es\n"
 "precision highp float;\n"
 "in vec2 aPos;\n"
 "in vec2 aUV;\n"
 "in vec4 aColorBGRA;\n"
 "out vec2 vUV;\n"
 "flat out vec4 vColor;\n"
 "void main() {\n"
 " gl_Position = vec4((aPos.x / 1920.0) * 2.0 - 1.0, (aPos.y / 1080.0) * 2.0 - 1.0, 0.0, 1.0);\n"
 " vUV = aUV;\n"
 " vColor = aColorBGRA;\n"
 "}\n";

static const char *TEXT_FS =
 "#version 300 es\n"
 "precision highp float;\n"
 "in vec2 vUV;\n"
 "flat in vec4 vColor;\n"
 "uniform sampler2D uAtlas;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " float a = vColor.a * texture(uAtlas, vUV).r;\n"
 " fragColor = vec4(vColor.rgb * a, a);\n"
 "}\n";

static const char *IMG_VS =
 "#version 300 es\n"
 "precision highp float;\n"
 "in vec2 aPos;\n"
 "in vec2 aUV;\n"
 "out vec2 vUV;\n"
 "void main() {\n"
 " gl_Position = vec4((aPos.x / 1920.0) * 2.0 - 1.0, (aPos.y / 1080.0) * 2.0 - 1.0, 0.0, 1.0);\n"
 " vUV = aUV;\n"
 "}\n";

static const char *IMG_FS =
 "#version 300 es\n"
 "precision highp float;\n"
 "in vec2 vUV;\n"
 "uniform sampler2D uTex;\n"
 "uniform vec4 uRect;\n"
 "uniform float uRadius;\n"
 "uniform int uMode;\n"
 "uniform vec4 uTint;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " if (uRadius > 0.0) {\n"
 "  float i = floor(gl_FragCoord.x) - uRect.x;\n"
 "  float j = floor(gl_FragCoord.y) - uRect.y;\n"
 "  float rw = uRect.z;\n"
 "  float rh = uRect.w;\n"
 "  float r = uRadius;\n"
 "  float dx = (i < r) ? (r - i - 1.0) : (i >= rw - r ? i - rw + r : 0.0);\n"
 "  float dy = (j < r) ? (r - j - 1.0) : (j >= rh - r ? j - rh + r : 0.0);\n"
 "  if (dx * dx + dy * dy > r * r) discard;\n"
 " }\n"
 " vec4 tex = texture(uTex, vUV);\n"
 " if (uMode == 0) {\n"
 "  fragColor = tex;\n"
 " } else if (uMode == 1) {\n"
 "  float a = tex.a * uTint.a;\n"
 "  fragColor = vec4(uTint.rgb * a, a);\n"
 " } else {\n"
 "  fragColor = tex * uTint.a;\n"
 " }\n"
 "}\n";

/* Direct presentation: one full-screen triangle copies the FBO (top-down rows, BGRA in the
 * RGBA channels) to the window back buffer (bottom-up rows, real RGBA). */
static const char *BLIT_VS =
 "#version 300 es\n"
 "void main() {\n"
 " gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
 "}\n";

static const char *BLIT_FS =
 "#version 300 es\n"
 "precision highp float;\n"
 "uniform sampler2D uTex;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " ivec2 p = ivec2(gl_FragCoord.xy);\n"
 " fragColor = texelFetch(uTex, ivec2(p.x, 1079 - p.y), 0).bgra;\n"
 "}\n";

static GLuint compile_shader(GLenum type, const char *src) {
 GLuint sh = g_gl.CreateShader(type);
 if (!sh) return 0;
 g_gl.ShaderSource(sh, 1, &src, NULL);
 g_gl.CompileShader(sh);
 GLint ok = 0;
 g_gl.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
 if (!ok) {
  g_gl.DeleteShader(sh);
  return 0;
 }
 return sh;
}

static GLuint link_program(const char *vs_src, const char *fs_src) {
 GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
 if (!vs) return 0;
 GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
 if (!fs) {
  g_gl.DeleteShader(vs);
  return 0;
 }
 GLuint prog = g_gl.CreateProgram();
 if (!prog) {
  g_gl.DeleteShader(vs);
  g_gl.DeleteShader(fs);
  return 0;
 }
 g_gl.AttachShader(prog, vs);
 g_gl.AttachShader(prog, fs);
 g_gl.LinkProgram(prog);
 g_gl.DeleteShader(vs);
 g_gl.DeleteShader(fs);
 GLint ok = 0;
 g_gl.GetProgramiv(prog, GL_LINK_STATUS, &ok);
 if (!ok) {
  g_gl.DeleteProgram(prog);
  return 0;
 }
 return prog;
}

static void bind_attrib_f(GLuint prog, const char *name, GLint comps,
                          unsigned stride_floats, unsigned offset_floats) {
 GLint loc = g_gl.GetAttribLocation(prog, name);
 if (loc < 0) return;
 g_gl.EnableVertexAttribArray((GLuint)loc);
 g_gl.VertexAttribPointer((GLuint)loc, comps, GL_FLOAT, GL_FALSE,
                          (GLsizei)(stride_floats * sizeof(float)),
                          (const void *)(uintptr_t)(offset_floats * sizeof(float)));
}

static int init_gl_resources(struct fmtv_gl *g) {
 if (g->initialized) return 1;
 if (g->failed) return 0;

 g->dpy = acquire_egl_display();
 if (g->dpy != EGL_NO_DISPLAY) g_step = "egl-context";
 if (g->dpy == EGL_NO_DISPLAY) goto fail;

 if (g_egl.BindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) goto fail;

 {
  const EGLint attr_31[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE};
  const EGLint attr_30[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
  g->ctx = g_egl.CreateContext(g->dpy, NULL, EGL_NO_CONTEXT, attr_31);
  if (g->ctx == EGL_NO_CONTEXT) {
   g->ctx = g_egl.CreateContext(g->dpy, NULL, EGL_NO_CONTEXT, attr_30);
  }
  if (g->ctx == EGL_NO_CONTEXT) goto fail;
 }

 if (g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, g->ctx) != EGL_TRUE) goto fail;

 for (int drain = 0; g_gl.GetError() != GL_NO_ERROR; drain++) {
  if (drain >= 16) goto fail;
 }
 g_step = "gl-version";
 GLint gl_major = 0, gl_minor = 0;
 g_gl.GetIntegerv(GL_MAJOR_VERSION, &gl_major);
 g_gl.GetIntegerv(GL_MINOR_VERSION, &gl_minor);
 if (g_gl.GetError() != GL_NO_ERROR || gl_major < 3) goto fail;
 g_gl_major = gl_major;
 g_gl_minor = gl_minor;
 g_step = "gl-resources";

 g_gl.GenTextures(1, &g->fbo_tex);
 g_gl.BindTexture(GL_TEXTURE_2D, g->fbo_tex);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
 g_gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
 g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
 g_gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, WIDTH, HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);

 g_gl.GenFramebuffers(1, &g->fbo);
 g_gl.BindFramebuffer(GL_FRAMEBUFFER, g->fbo);
 g_gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->fbo_tex, 0);
 if (g_gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) goto fail;

 g_gl.GenTextures(1, &g->atlas_tex);
 g_gl.ActiveTexture(GL_TEXTURE0);
 g_gl.BindTexture(GL_TEXTURE_2D, g->atlas_tex);
 g->active_tex0 = g->atlas_tex;
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
 g_gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
 g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
 g_gl.TexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)ATLAS_W, (GLsizei)ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
 g->shelf_x = 1;
 g->shelf_y = 1;
 g->shelf_h = 0;

 g_step = "shaders";
 g->prog_rect = link_program(RECT_VS, RECT_FS);
 g->prog_text = link_program(TEXT_VS, TEXT_FS);
 g->prog_img = link_program(IMG_VS, IMG_FS);
 if (!g->prog_rect || !g->prog_text || !g->prog_img) goto fail;

 g_step = "gl-buffers";
 g->u_text_atlas = g_gl.GetUniformLocation(g->prog_text, "uAtlas");
 g->u_img_tex = g_gl.GetUniformLocation(g->prog_img, "uTex");
 g->u_img_rect = g_gl.GetUniformLocation(g->prog_img, "uRect");
 g->u_img_radius = g_gl.GetUniformLocation(g->prog_img, "uRadius");
 g->u_img_mode = g_gl.GetUniformLocation(g->prog_img, "uMode");
 g->u_img_tint = g_gl.GetUniformLocation(g->prog_img, "uTint");

 g_gl.UseProgram(g->prog_text);
 g_gl.Uniform1i(g->u_text_atlas, 0);
 g_gl.UseProgram(g->prog_img);
 g_gl.Uniform1i(g->u_img_tex, 0);

 g_gl.GenBuffers(1, &g->vbo);
 g_gl.GenBuffers(1, &g->ibo);
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof g->vbo_buf, NULL, GL_STREAM_DRAW);

 {
  uint16_t *indices = malloc((size_t)MAX_BATCH_QUADS * 6u * sizeof(uint16_t));
  if (!indices) goto fail;
  for (unsigned q = 0; q < MAX_BATCH_QUADS; q++) {
   uint16_t base = (uint16_t)(q * 4u);
   indices[q * 6u + 0u] = base;
   indices[q * 6u + 1u] = (uint16_t)(base + 1u);
   indices[q * 6u + 2u] = (uint16_t)(base + 2u);
   indices[q * 6u + 3u] = base;
   indices[q * 6u + 4u] = (uint16_t)(base + 2u);
   indices[q * 6u + 5u] = (uint16_t)(base + 3u);
  }
  g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
  g_gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(MAX_BATCH_QUADS * 6u * sizeof(uint16_t)),
                  indices, GL_STATIC_DRAW);
  free(indices);
 }

 g_gl.GenVertexArrays(1, &g->vao_rect);
 g_gl.BindVertexArray(g->vao_rect);
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
 bind_attrib_f(g->prog_rect, "aPos", 2, RECT_FLOATS, 0u);
 bind_attrib_f(g->prog_rect, "aRect", 4, RECT_FLOATS, 2u);
 bind_attrib_f(g->prog_rect, "aRadius", 1, RECT_FLOATS, 6u);
 bind_attrib_f(g->prog_rect, "aTopBGRA", 4, RECT_FLOATS, 7u);
 bind_attrib_f(g->prog_rect, "aBotBGRA", 4, RECT_FLOATS, 11u);

 g_gl.GenVertexArrays(1, &g->vao_text);
 g_gl.BindVertexArray(g->vao_text);
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
 bind_attrib_f(g->prog_text, "aPos", 2, TEXT_FLOATS, 0u);
 bind_attrib_f(g->prog_text, "aUV", 2, TEXT_FLOATS, 2u);
 bind_attrib_f(g->prog_text, "aColorBGRA", 4, TEXT_FLOATS, 4u);

 g_gl.GenVertexArrays(1, &g->vao_img);
 g_gl.BindVertexArray(g->vao_img);
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
 bind_attrib_f(g->prog_img, "aPos", 2, IMG_FLOATS, 0u);
 bind_attrib_f(g->prog_img, "aUV", 2, IMG_FLOATS, 2u);

 g_gl.BindVertexArray(0);
 g_gl.Disable(GL_DITHER);
 g_gl.Disable(GL_DEPTH_TEST);
 g_gl.Disable(GL_CULL_FACE);
 g_gl.Disable(GL_STENCIL_TEST);
 g_gl.Enable(GL_BLEND);
 g_gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
 g_gl.Viewport(0, 0, WIDTH, HEIGHT);

 if (g_gl.GetError() != GL_NO_ERROR) goto fail;

 g->initialized = 1;
 g_step = "ok";
 return 1;

fail:
 g->failed = 1;
 return 0;
}

/* ---- Cache Eviction ---- */

static void evict_tex(struct fmtv_gl *g, struct gl_tex_entry *e, int delete_gl) {
 GL_LRU_UNLINK(g->tex_head, g->tex_tail, e);
 size_t b = (size_t)(e->hash & (TEX_BUCKETS - 1u));
 struct gl_tex_entry **pp = &g->tex_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 g->tex_bytes -= e->bytes;
 g->tex_entries--;
 if (delete_gl && e->tex) {
  if (g->active_tex0 == e->tex) g->active_tex0 = 0;
  g_gl.DeleteTextures(1, &e->tex);
 }
 free(e);
}

static void evict_glyph(struct fmtv_gl *g, struct gl_glyph_entry *e) {
 GL_LRU_UNLINK(g->glyph_head, g->glyph_tail, e);
 size_t b = (size_t)(e->hash & (GLYPH_BUCKETS - 1u));
 struct gl_glyph_entry **pp = &g->glyph_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 g->glyph_entries--;
 free(e);
}

static void clear_all_glyphs(struct fmtv_gl *g) {
 while (g->glyph_tail) evict_glyph(g, g->glyph_tail);
}

/* ---- Batching ---- */

static int flush_batch(struct fmtv_gl *g) {
 if (g->batch_quads == 0) return 0;
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BufferSubData(GL_ARRAY_BUFFER, 0,
                    (GLsizeiptr)(g->batch_quads * 4u * g->batch_stride_floats * sizeof(float)),
                    g->vbo_buf);
 if (g->batch_mode == BATCH_RECT) {
  g_gl.UseProgram(g->prog_rect);
  g_gl.BindVertexArray(g->vao_rect);
 } else if (g->batch_mode == BATCH_TEXT) {
  g_gl.UseProgram(g->prog_text);
  g_gl.BindVertexArray(g->vao_text);
  if (g->active_tex0 != g->atlas_tex) {
   g_gl.ActiveTexture(GL_TEXTURE0);
   g_gl.BindTexture(GL_TEXTURE_2D, g->atlas_tex);
   g->active_tex0 = g->atlas_tex;
  }
 } else {
  g->batch_quads = 0;
  return 0;
 }
 g_gl.DrawElements(GL_TRIANGLES, (GLsizei)(g->batch_quads * 6u), GL_UNSIGNED_SHORT, NULL);
 g->last_draw_calls++;
 g->batch_quads = 0;
 return 0;
}

static int ensure_batch(struct fmtv_gl *g, enum batch_kind mode, unsigned stride_floats) {
 if (g->batch_quads > 0 && (g->batch_mode != mode || g->batch_quads >= MAX_BATCH_QUADS)) {
  if (flush_batch(g) < 0) return -2;
 }
 g->batch_mode = mode;
 g->batch_stride_floats = stride_floats;
 return 0;
}

/* ---- Public Backend Entry Points ---- */

struct fmtv_gl *fmtv_gl_create(void *cb_ctx, unsigned axes_mask,
                               fmtv_gl_load_fra1_fn load_fra1,
                               fmtv_gl_render_glyph_fn render_glyph) {
 if (fmtv_gl_env_disabled()) return NULL;
 struct fmtv_gl *g = calloc(1, sizeof *g);
 if (!g) return NULL;
 g->cb_ctx = cb_ctx;
 g->axes_mask = axes_mask;
 g->load_fra1 = load_fra1;
 g->render_glyph = render_glyph;
 g->dpy = EGL_NO_DISPLAY;
 g->ctx = EGL_NO_CONTEXT;
 return g;
}

int fmtv_gl_info(const struct fmtv_gl *g, int *major, int *minor, unsigned *platform,
                 const char **step, unsigned *err) {
 *major = g_gl_major;
 *minor = g_gl_minor;
 *platform = (unsigned)g_egl_platform;
 *step = g_step;
 *err = g_err;
 return g && g->initialized && !g->failed;
}

void fmtv_gl_destroy(struct fmtv_gl *g) {
 if (!g) return;
 if (g->dpy != EGL_NO_DISPLAY) {
  int can_delete_gl = 0;
  if (g->ctx != EGL_NO_CONTEXT) {
   /* The window surface goes first: the caller releases the native surface after this. */
   (void)release_window(g);
   can_delete_gl = ensure_current(g);
   if (can_delete_gl) {
    while (g->tex_tail) evict_tex(g, g->tex_tail, 1);
    if (g->atlas_tex) g_gl.DeleteTextures(1, &g->atlas_tex);
    if (g->fbo) g_gl.DeleteFramebuffers(1, &g->fbo);
    if (g->fbo_tex) g_gl.DeleteTextures(1, &g->fbo_tex);
    if (g->vao_rect) g_gl.DeleteVertexArrays(1, &g->vao_rect);
    if (g->vao_text) g_gl.DeleteVertexArrays(1, &g->vao_text);
    if (g->vao_img) g_gl.DeleteVertexArrays(1, &g->vao_img);
    if (g->vbo) g_gl.DeleteBuffers(1, &g->vbo);
    if (g->ibo) g_gl.DeleteBuffers(1, &g->ibo);
    if (g->prog_rect) g_gl.DeleteProgram(g->prog_rect);
    if (g->prog_text) g_gl.DeleteProgram(g->prog_text);
    if (g->prog_img) g_gl.DeleteProgram(g->prog_img);
    if (g->prog_blit) g_gl.DeleteProgram(g->prog_blit);
    if (g->vao_blit) g_gl.DeleteVertexArrays(1, &g->vao_blit);
    g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
   }
   g_egl.DestroyContext(g->dpy, g->ctx);
   g->ctx = EGL_NO_CONTEXT;
  }
  while (g->tex_tail) evict_tex(g, g->tex_tail, 0);
  release_egl_display();
  g->dpy = EGL_NO_DISPLAY;
 } else {
  while (g->tex_tail) evict_tex(g, g->tex_tail, 0);
 }
 clear_all_glyphs(g);
 free(g);
}

void fmtv_gl_evict_all_photos(struct fmtv_gl *g) {
 if (!g || !g->tex_head) return;
 int has_ctx = g->initialized && ensure_current(g);
 struct gl_tex_entry *e = g->tex_head;
 while (e) {
  struct gl_tex_entry *next = e->next;
  if (e->is_photo) evict_tex(g, e, has_ctx);
  e = next;
 }
}

void fmtv_gl_evict_photo(struct fmtv_gl *g, const char *name) {
 if (!g || !name || !g->tex_head) return;
 int has_ctx = g->initialized && ensure_current(g);
 struct gl_tex_entry *e = g->tex_head;
 while (e) {
  struct gl_tex_entry *next = e->next;
  if (e->is_photo && strcmp(e->name, name) == 0) evict_tex(g, e, has_ctx);
  e = next;
 }
}

int fmtv_gl_begin_frame(struct fmtv_gl *g, int full) {
 if (!g || g->failed) return -2;
 if (!g->initialized) {
  uint64_t start_t0 = tm_now();
  int ready = init_gl_resources(g);
  g->tm.start_ns += tm_now() - start_t0;
  if (!ready) return -2;
 } else if (!ensure_current(g)) {
  g->failed = 1;
  return -2;
 }
 for (int drain = 0; g_gl.GetError() != GL_NO_ERROR; drain++) {
  if (drain >= 16) {
   g->failed = 1;
   return -2;
  }
 }
 g->batch_mode = BATCH_NONE;
 g->batch_quads = 0;
 g->last_draw_calls = 0;
 g->last_readback_calls = 0;
 g->last_readback_bytes = 0;

 g_gl.BindFramebuffer(GL_FRAMEBUFFER, g->fbo);
 g_gl.Viewport(0, 0, WIDTH, HEIGHT);
 if (full) {
  g_gl.Disable(GL_SCISSOR_TEST);
  g_gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  g_gl.Clear(GL_COLOR_BUFFER_BIT);
 }
 return 0;
}

int fmtv_gl_begin_rect(struct fmtv_gl *g, int dx0, int dy0, int dx1, int dy1, int need_clear) {
 if (flush_batch(g) < 0) return -2;
 if (dx0 == 0 && dy0 == 0 && dx1 == WIDTH && dy1 == HEIGHT) {
  g_gl.Disable(GL_SCISSOR_TEST);
 } else {
  g_gl.Enable(GL_SCISSOR_TEST);
  g_gl.Scissor((GLint)dx0, (GLint)dy0, (GLsizei)(dx1 - dx0), (GLsizei)(dy1 - dy0));
 }
 if (need_clear) {
  g_gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  g_gl.Clear(GL_COLOR_BUFFER_BIT);
 }
 return 0;
}

int fmtv_gl_draw_rect(struct fmtv_gl *g, int x, int y, int w, int h,
                      uint32_t top, int radius, uint32_t bottom) {
 unsigned top_a = top >> 24;
 unsigned bot_a = bottom >> 24;
 if (top_a == 0 && bot_a == 0) return 0;

 if (radius > w / 2) radius = w / 2;
 if (radius > h / 2) radius = h / 2;
 if (radius < 0) radius = 0;

 if (ensure_batch(g, BATCH_RECT, RECT_FLOATS) < 0) return -2;

 float fx0 = (float)x;
 float fy0 = (float)y;
 float fx1 = (float)(x + w);
 float fy1 = (float)(y + h);
 float fw = (float)w;
 float fh = (float)h;
 float fr = (float)radius;

 float tb = (float)(top & 255u) / 255.0f;
 float tg = (float)((top >> 8) & 255u) / 255.0f;
 float tr = (float)((top >> 16) & 255u) / 255.0f;
 float ta = (float)top_a / 255.0f;

 float bb = (float)(bottom & 255u) / 255.0f;
 float bg = (float)((bottom >> 8) & 255u) / 255.0f;
 float br = (float)((bottom >> 16) & 255u) / 255.0f;
 float ba = (float)bot_a / 255.0f;

 float *v = g->vbo_buf + (size_t)g->batch_quads * 4u * RECT_FLOATS;
 const float px[4] = {fx0, fx1, fx1, fx0};
 const float py[4] = {fy0, fy0, fy1, fy1};
 for (int q = 0; q < 4; q++) {
  float *dst = v + (size_t)q * RECT_FLOATS;
  dst[0] = px[q];
  dst[1] = py[q];
  dst[2] = fx0;
  dst[3] = fy0;
  dst[4] = fw;
  dst[5] = fh;
  dst[6] = fr;
  dst[7] = tb;
  dst[8] = tg;
  dst[9] = tr;
  dst[10] = ta;
  dst[11] = bb;
  dst[12] = bg;
  dst[13] = br;
  dst[14] = ba;
 }
 g->batch_quads++;
 return 0;
}

static int get_or_upload_glyph(struct fmtv_gl *g, uint8_t font, uint32_t size,
                               uint32_t weight, uint32_t glyph_id,
                               const struct gl_glyph_entry **out_ge) {
 if (font >= 8u) return -1;
 uint32_t eff_weight = (g->axes_mask & (1u << font)) ? weight : 0u;
 uint64_t h = hash_glyph_key(font, size, eff_weight, glyph_id);
 size_t b = (size_t)(h & (GLYPH_BUCKETS - 1u));
 for (struct gl_glyph_entry *e = g->glyph_buckets[b]; e; e = e->hnext) {
  if (e->hash == h && e->font == font && e->size == size &&
      e->eff_weight == eff_weight && e->glyph_id == glyph_id) {
   GL_LRU_TOUCH(g->glyph_head, g->glyph_tail, e);
   *out_ge = e;
   return 0;
  }
 }

 int16_t left = 0, top = 0;
 uint16_t gw = 0, gh = 0;
 uint8_t *alpha = NULL;
 uint64_t decode_t0 = tm_now();
 int glyph_rc = g->render_glyph(g->cb_ctx, font, size, weight, glyph_id, &left, &top, &gw, &gh, &alpha);
 g->tm.decode_ns += tm_now() - decode_t0;
 if (glyph_rc < 0) {
  return -1;
 }

 uint16_t ax = 0, ay = 0;
 if (gw > 0 && gh > 0) {
  if ((unsigned)gw > ATLAS_W - 2u || (unsigned)gh > ATLAS_H - 2u) {
   free(alpha);
   return -1;
  }
  if ((unsigned)g->shelf_x + (unsigned)gw + 1u > ATLAS_W) {
   g->shelf_y = (uint16_t)(g->shelf_y + g->shelf_h + 1u);
   g->shelf_x = 1u;
   g->shelf_h = 0u;
  }
  if ((unsigned)g->shelf_y + (unsigned)gh + 1u > ATLAS_H) {
   if (flush_batch(g) < 0) {
    free(alpha);
    return -2;
   }
   clear_all_glyphs(g);
   g->shelf_x = 1u;
   g->shelf_y = 1u;
   g->shelf_h = 0u;
   g->atlas_gen++;
  }
  ax = g->shelf_x;
  ay = g->shelf_y;
  g->shelf_x = (uint16_t)(g->shelf_x + gw + 1u);
  if (gh > g->shelf_h) g->shelf_h = gh;

  if (g->active_tex0 != g->atlas_tex) {
   g_gl.ActiveTexture(GL_TEXTURE0);
   g_gl.BindTexture(GL_TEXTURE_2D, g->atlas_tex);
   g->active_tex0 = g->atlas_tex;
  }
  g_gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  uint64_t upload_t0 = tm_now();
  g_gl.TexSubImage2D(GL_TEXTURE_2D, 0, (GLint)ax, (GLint)ay, (GLsizei)gw, (GLsizei)gh,
                     GL_RED, GL_UNSIGNED_BYTE, alpha);
  g->tm.upload_ns += tm_now() - upload_t0;
  free(alpha);
 } else {
  free(alpha);
 }

 while (g->glyph_entries >= MAX_GL_GLYPH_ENTRIES && g->glyph_tail) {
  evict_glyph(g, g->glyph_tail);
 }
 struct gl_glyph_entry *e = calloc(1, sizeof *e);
 if (!e) return -1;
 e->hash = h;
 e->font = font;
 e->size = size;
 e->eff_weight = eff_weight;
 e->glyph_id = glyph_id;
 e->left = left;
 e->top = top;
 e->width = gw;
 e->rows = gh;
 e->ax = ax;
 e->ay = ay;
 e->hnext = g->glyph_buckets[b];
 g->glyph_buckets[b] = e;
 GL_LRU_PUSH_HEAD(g->glyph_head, g->glyph_tail, e);
 g->glyph_entries++;
 *out_ge = e;
 return 0;
}

int fmtv_gl_draw_text(struct fmtv_gl *g,
                      const struct fmtv_gl_shaped_glyph *glyphs, uint32_t count, int extent,
                      int x, int y, int w, int h, uint32_t color,
                      unsigned size, unsigned weight,
                      int aligned, int right_align,
                      int dx0, int dy0, int dx1, int dy1) {
 if (aligned) {
  if (extent < 0) return -1;
  unsigned shift = extent < w ? ((unsigned)w - (unsigned)extent) / (right_align ? 1u : 2u) : 0u;
  x += (int)shift;
  w -= (int)shift;
 }

 int cx0 = x > dx0 ? x : dx0;
 int cx1 = x + w < dx1 ? x + w : dx1;
 int cy0 = y > dy0 ? y : dy0;
 int cy1 = y + h < dy1 ? y + h : dy1;
 if (cx0 >= cx1 || cy0 >= cy1) return 0;

 unsigned ca = color >> 24;
 float cb = (float)(color & 255u) / 255.0f;
 float cg = (float)((color >> 8) & 255u) / 255.0f;
 float cr = (float)((color >> 16) & 255u) / 255.0f;
 float ca_f = (float)ca / 255.0f;

 for (uint32_t idx = 0; idx < count; idx++) {
  const struct fmtv_gl_shaped_glyph *sg = &glyphs[idx];
  const struct gl_glyph_entry *ge = NULL;
  int grc = get_or_upload_glyph(g, sg->font, size, weight, sg->glyph_id, &ge);
  if (grc < 0) return grc;
  if (!ge->width || !ge->rows || ca == 0) continue;

  int gx = x + sg->rel_pen + ge->left + sg->x_off;
  int gy = y + sg->rel_baseline - ge->top - sg->y_off;
  int rx0 = gx > cx0 ? gx : cx0;
  int rx1 = gx + (int)ge->width < cx1 ? gx + (int)ge->width : cx1;
  int ry0 = gy > cy0 ? gy : cy0;
  int ry1 = gy + (int)ge->rows < cy1 ? gy + (int)ge->rows : cy1;
  if (rx0 >= rx1 || ry0 >= ry1) continue;

  if (ensure_batch(g, BATCH_TEXT, TEXT_FLOATS) < 0) return -2;

  float u0 = (float)((unsigned)ge->ax + (unsigned)(rx0 - gx)) / (float)ATLAS_W;
  float v0 = (float)((unsigned)ge->ay + (unsigned)(ry0 - gy)) / (float)ATLAS_H;
  float u1 = (float)((unsigned)ge->ax + (unsigned)(rx1 - gx)) / (float)ATLAS_W;
  float v1 = (float)((unsigned)ge->ay + (unsigned)(ry1 - gy)) / (float)ATLAS_H;

  float fx0 = (float)rx0, fy0 = (float)ry0, fx1 = (float)rx1, fy1 = (float)ry1;
  const float px[4] = {fx0, fx1, fx1, fx0};
  const float py[4] = {fy0, fy0, fy1, fy1};
  const float pu[4] = {u0, u1, u1, u0};
  const float pv[4] = {v0, v0, v1, v1};

  float *v = g->vbo_buf + (size_t)g->batch_quads * 4u * TEXT_FLOATS;
  for (int q = 0; q < 4; q++) {
   float *dst = v + (size_t)q * TEXT_FLOATS;
   dst[0] = px[q];
   dst[1] = py[q];
   dst[2] = pu[q];
   dst[3] = pv[q];
   dst[4] = cb;
   dst[5] = cg;
   dst[6] = cr;
   dst[7] = ca_f;
  }
  g->batch_quads++;
 }
 return 0;
}

static int get_or_upload_tex(struct fmtv_gl *g, const char *name, int is_photo,
                             const struct fmtv_gl_photo_sig *psig,
                             const struct gl_tex_entry **out_te) {
 *out_te = NULL;
 if (is_photo && (!psig || !psig->valid)) {
  fmtv_gl_evict_photo(g, name);
  return 0;
 }
 uint64_t h = hash_tex_key(name, is_photo);
 size_t b = (size_t)(h & (TEX_BUCKETS - 1u));
 for (struct gl_tex_entry *e = g->tex_buckets[b]; e; e = e->hnext) {
  if (e->hash == h && e->is_photo == is_photo && strcmp(e->name, name) == 0) {
   if (!is_photo || gl_psig_equal(&e->psig, psig)) {
    GL_LRU_TOUCH(g->tex_head, g->tex_tail, e);
    *out_te = e;
    return 1;
   }
   evict_tex(g, e, 1);
   break;
  }
 }

 uint32_t sw = 0, sh = 0;
 int opaque = 0;
 uint32_t *pixels = NULL;
 uint64_t decode_t0 = tm_now();
 int lrc = g->load_fra1(g->cb_ctx, name, is_photo, psig, &sw, &sh, &opaque, &pixels);
 g->tm.decode_ns += tm_now() - decode_t0;
 if (lrc <= 0) {
  free(pixels);
  if (is_photo) fmtv_gl_evict_photo(g, name);
  return lrc;
 }

 size_t count = (size_t)sw * (size_t)sh;
 size_t pbytes = count * sizeof(uint32_t);
 if (pbytes > MAX_GL_TEX_BYTES) {
  free(pixels);
  return -1;
 }

 if (!opaque) {
  for (size_t i = 0; i < count; i++) {
   uint32_t px = pixels[i];
   unsigned a = px >> 24;
   if (a == 0u) {
    pixels[i] = 0u;
   } else if (a < 255u) {
    unsigned pr = (((px >> 16) & 255u) * a + 127u) / 255u;
    unsigned pg = (((px >> 8) & 255u) * a + 127u) / 255u;
    unsigned pb = ((px & 255u) * a + 127u) / 255u;
    pixels[i] = (a << 24) | (pr << 16) | (pg << 8) | pb;
   }
  }
 }

 while ((g->tex_entries >= MAX_GL_TEX_ENTRIES || g->tex_bytes + pbytes > MAX_GL_TEX_BYTES) &&
        g->tex_tail) {
  evict_tex(g, g->tex_tail, 1);
 }

 GLuint tex = 0;
 g_gl.GenTextures(1, &tex);
 if (!tex) {
  free(pixels);
  return -2;
 }
 g_gl.ActiveTexture(GL_TEXTURE0);
 g_gl.BindTexture(GL_TEXTURE_2D, tex);
 g->active_tex0 = tex;
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
 g_gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
 g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
 uint64_t upload_t0 = tm_now();
 g_gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)sw, (GLsizei)sh, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
 g->tm.upload_ns += tm_now() - upload_t0;
 free(pixels);

 if (g_gl.GetError() != GL_NO_ERROR) {
  g->active_tex0 = 0;
  g_gl.DeleteTextures(1, &tex);
  return -2;
 }

 struct gl_tex_entry *e = calloc(1, sizeof *e);
 if (!e) {
  g->active_tex0 = 0;
  g_gl.DeleteTextures(1, &tex);
  return -1;
 }
 e->hash = h;
 snprintf(e->name, sizeof e->name, "%s", name);
 e->is_photo = is_photo;
 if (psig) e->psig = *psig;
 e->sw = sw;
 e->sh = sh;
 e->opaque = opaque;
 e->bytes = pbytes;
 e->tex = tex;
 e->hnext = g->tex_buckets[b];
 g->tex_buckets[b] = e;
 GL_LRU_PUSH_HEAD(g->tex_head, g->tex_tail, e);
 g->tex_bytes += pbytes;
 g->tex_entries++;
 *out_te = e;
 return 1;
}

int fmtv_gl_draw_image(struct fmtv_gl *g, const char *name, int is_photo,
                       const struct fmtv_gl_photo_sig *psig,
                       int x, int y, int w, int h,
                       uint32_t tint, unsigned style, int animated) {
 if (flush_batch(g) < 0) return -2;

 const struct gl_tex_entry *te = NULL;
 int trc = get_or_upload_tex(g, name, is_photo, psig, &te);
 if (trc <= 0) return trc;

 unsigned sw = te->sw, sh = te->sh;
 unsigned cw = sw, ch = sh, cx = 0, cy = 0, radius = style & 255u;
 int off_x = 0, off_y = 0, rw = w, rh = h;
 if (style & 256u) {
  if ((uint64_t)w * sh > (uint64_t)h * sw) ch = sw * (unsigned)h / (unsigned)w;
  else cw = sh * (unsigned)w / (unsigned)h;
  if (!cw) cw = 1u;
  if (!ch) ch = 1u;
  cx = (sw - cw) / 2u;
  cy = (sh - ch) / 2u;
 } else {
  int dw = w, dh = h;
  if ((uint64_t)w * sh > (uint64_t)h * sw) dw = (int)((uint64_t)h * sw / sh);
  else dh = (int)((uint64_t)w * sh / sw);
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  off_x = (w - dw) / 2;
  off_y = (h - dh) / 2;
  rw = dw;
  rh = dh;
 }
 if (animated) {
  unsigned zoom = (style >> 16) & 255u, pan = style >> 24;
  unsigned zw = cw * 1000u / (1000u + zoom), zh = ch * 1000u / (1000u + zoom);
  if (!zw) zw = 1u;
  if (!zh) zh = 1u;
  cx += (cw - zw) * pan / 100u;
  cy += (ch - zh) / 2u;
  cw = zw;
  ch = zh;
 }
 if (radius > (unsigned)rw / 2u) radius = (unsigned)rw / 2u;
 if (radius > (unsigned)rh / 2u) radius = (unsigned)rh / 2u;

 int px0 = x + off_x;
 int py0 = y + off_y;
 float fx0 = (float)px0;
 float fy0 = (float)py0;
 float fx1 = (float)(px0 + rw);
 float fy1 = (float)(py0 + rh);
 float u0 = (float)cx / (float)sw;
 float v0 = (float)cy / (float)sh;
 float u1 = (float)(cx + cw) / (float)sw;
 float v1 = (float)(cy + ch) / (float)sh;

 float verts[4u * IMG_FLOATS] = {
  fx0, fy0, u0, v0,
  fx1, fy0, u1, v0,
  fx1, fy1, u1, v1,
  fx0, fy1, u0, v1,
 };

 g_gl.UseProgram(g->prog_img);
 g_gl.BindVertexArray(g->vao_img);
 if (g->active_tex0 != te->tex) {
  g_gl.ActiveTexture(GL_TEXTURE0);
  g_gl.BindTexture(GL_TEXTURE_2D, te->tex);
  g->active_tex0 = te->tex;
 }
 g_gl.Uniform1i(g->u_img_tex, 0);
 g_gl.Uniform4f(g->u_img_rect, fx0, fy0, (float)rw, (float)rh);
 g_gl.Uniform1f(g->u_img_radius, (float)radius);

 int mode = animated ? 2 : (tint != 0u ? 1 : 0);
 g_gl.Uniform1i(g->u_img_mode, mode);
 if (animated) {
  g_gl.Uniform4f(g->u_img_tint, 0.0f, 0.0f, 0.0f, (float)tint / 255.0f);
 } else if (tint != 0u) {
  float tb = (float)(tint & 255u) / 255.0f;
  float tg = (float)((tint >> 8) & 255u) / 255.0f;
  float tr = (float)((tint >> 16) & 255u) / 255.0f;
  float ta = (float)(tint >> 24) / 255.0f;
  g_gl.Uniform4f(g->u_img_tint, tb, tg, tr, ta);
 } else {
  g_gl.Uniform4f(g->u_img_tint, 0.0f, 0.0f, 0.0f, 1.0f);
 }

 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 g_gl.BufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)sizeof verts, verts);
 g_gl.DrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, NULL);
 g->last_draw_calls++;
 return 0;
}

int fmtv_gl_end_frame(struct fmtv_gl *g, const struct fmtv_gl_rect *rects,
                      int rect_count, int full, uint32_t *pixels_out) {
 if (flush_batch(g) < 0) return -2;
 g_gl.Disable(GL_SCISSOR_TEST);

 if (g->fail_next) {
  g->fail_next = 0;
  return -2;
 }
 if (g_gl.GetError() != GL_NO_ERROR) {
  return -2;
 }

 if (rect_count <= 0 || !pixels_out) {
  g->frames_gpu++;
  return 0;
 }

 struct fmtv_gl_rect read_rects[16];
 int read_count = 0;
 if (full || rect_count == 1) {
  read_rects[0] = rects[0];
  read_count = 1;
 } else {
  int bx0 = rects[0].x0, by0 = rects[0].y0, bx1 = rects[0].x1, by1 = rects[0].y1;
  uint64_t dirty_area = 0;
  for (int k = 0; k < rect_count; k++) {
   if (rects[k].x0 < bx0) bx0 = rects[k].x0;
   if (rects[k].y0 < by0) by0 = rects[k].y0;
   if (rects[k].x1 > bx1) bx1 = rects[k].x1;
   if (rects[k].y1 > by1) by1 = rects[k].y1;
   dirty_area += (uint64_t)(rects[k].x1 - rects[k].x0) * (uint64_t)(rects[k].y1 - rects[k].y0);
  }
  uint64_t bbox_area = (uint64_t)(bx1 - bx0) * (uint64_t)(by1 - by0);
  if (bbox_area <= dirty_area * 2u) {
   read_rects[0] = (struct fmtv_gl_rect){bx0, by0, bx1, by1};
   read_count = 1;
  } else {
   for (int k = 0; k < rect_count && k < 16; k++) {
    read_rects[k] = rects[k];
   }
   read_count = rect_count < 16 ? rect_count : 16;
  }
 }

 g_gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
 g_gl.PixelStorei(GL_PACK_ROW_LENGTH, WIDTH);
 for (int k = 0; k < read_count; k++) {
  int dx0 = read_rects[k].x0, dy0 = read_rects[k].y0;
  int rw = read_rects[k].x1 - dx0;
  int rh = read_rects[k].y1 - dy0;
  if (rw <= 0 || rh <= 0) continue;
  g_gl.ReadPixels((GLint)dx0, (GLint)dy0, (GLsizei)rw, (GLsizei)rh,
                  GL_RGBA, GL_UNSIGNED_BYTE,
                  pixels_out + (size_t)dy0 * WIDTH + (size_t)dx0);
  g->last_readback_calls++;
  g->last_readback_bytes += (size_t)rw * (size_t)rh * sizeof(uint32_t);
 }
 g_gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);

 if (g_gl.GetError() != GL_NO_ERROR) {
  return -2;
 }

 g->frames_gpu++;
 return 0;
}

/* ---- Direct presentation ---- */

static int attach_window_untimed(struct fmtv_gl *g, void *native_window) {
 g_step = "egl-window-symbols";
 g_err = 0;
 if (!g_egl.ChooseConfig || !g_egl.GetConfigAttrib || !g_egl.CreateWindowSurface ||
     !g_egl.DestroySurface || !g_egl.QuerySurface || !g_egl.SwapBuffers || !g_gl.DrawArrays ||
     !g_gl.DrawBuffers || !g_gl.ReadBuffer) return -2;
 int pbuffer = 0;
#ifdef FMTV_RASTER_TEST
 pbuffer = native_window == fmtv_gl_test_pbuffer_window();
 if (pbuffer && !g_egl.CreatePbufferSurface) return -2;
#endif

 const EGLint want[] = {EGL_SURFACE_TYPE, pbuffer ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
                        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
 EGLConfig configs[32];
 EGLint count = 0;
 if (g_egl.ChooseConfig(g->dpy, want, configs, 32, &count) != EGL_TRUE) return fail_egl("egl-window-config");
 /* First exact 8888, else first 888 without alpha: the window is ARGB8888. */
 EGLConfig pick = NULL;
 struct fmtv_gl_window_info *wi = &g->win_info;
 memset(wi, 0, sizeof *wi);
 for (EGLint i = 0; i < count && i < 32; i++) {
  EGLint red = 0, green = 0, blue = 0, alpha = 0;
  if (g_egl.GetConfigAttrib(g->dpy, configs[i], EGL_RED_SIZE, &red) != EGL_TRUE ||
      g_egl.GetConfigAttrib(g->dpy, configs[i], EGL_GREEN_SIZE, &green) != EGL_TRUE ||
      g_egl.GetConfigAttrib(g->dpy, configs[i], EGL_BLUE_SIZE, &blue) != EGL_TRUE ||
      g_egl.GetConfigAttrib(g->dpy, configs[i], EGL_ALPHA_SIZE, &alpha) != EGL_TRUE)
   return fail_egl("egl-window-config-attrib");
  if (red != 8 || green != 8 || blue != 8 || (alpha != 8 && alpha != 0)) continue;
  if (pick && (wi->alpha == 8 || alpha == 0)) continue;
  pick = configs[i];
  wi->red = red;
  wi->green = green;
  wi->blue = blue;
  wi->alpha = alpha;
 }
 if (!pick) {
  g_step = "egl-window-config-none";
  return -2;
 }
 EGLint config_id = 0, surface_type = 0;
 if (g_egl.GetConfigAttrib(g->dpy, pick, EGL_CONFIG_ID, &config_id) != EGL_TRUE ||
     g_egl.GetConfigAttrib(g->dpy, pick, EGL_SURFACE_TYPE, &surface_type) != EGL_TRUE)
  return fail_egl("egl-window-config-attrib");
 wi->config_id = config_id;
 wi->surface_type = surface_type;

 if (pbuffer) {
  const EGLint size[] = {EGL_WIDTH, WIDTH, EGL_HEIGHT, HEIGHT, EGL_NONE};
  g->win = g_egl.CreatePbufferSurface(g->dpy, pick, size);
 } else {
  g->win = g_egl.CreateWindowSurface(g->dpy, pick, native_window, NULL);
 }
 if (g->win == EGL_NO_SURFACE) return fail_egl("egl-window-surface");
 /* From here every failure leaves g->win for release_window. */
 if (g->test_fail_direct == 1) {
  g->test_fail_direct = 0;
  g_step = "egl-window-surface-test";
  return -2;
 }
 EGLint width = 0, height = 0, swap = 0;
 if (g_egl.QuerySurface(g->dpy, g->win, EGL_WIDTH, &width) != EGL_TRUE ||
     g_egl.QuerySurface(g->dpy, g->win, EGL_HEIGHT, &height) != EGL_TRUE)
  return fail_egl("egl-window-size");
 if (width != WIDTH || height != HEIGHT) {
  g_step = "egl-window-size";
  return -2;
 }
 if (g_egl.QuerySurface(g->dpy, g->win, EGL_SWAP_BEHAVIOR, &swap) != EGL_TRUE)
  return fail_egl("egl-window-swap-behavior");
 wi->swap_behavior = swap;
 wi->buffer_age_ext = has_ext(g_egl.QueryString(g->dpy, EGL_EXTENSIONS), "EGL_EXT_buffer_age");
 wi->buffer_age = wi->buffer_age_ext ? 0 : -1;
 if (g_egl.MakeCurrent(g->dpy, g->win, g->win, g->ctx) != EGL_TRUE) return fail_egl("egl-window-current");
 /* A context first made current without a surface may start with draw/read buffer NONE on
  * the default framebuffer (host Mesa does): select the back buffer explicitly. */
 const GLenum back = GL_BACK;
 g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
 g_gl.DrawBuffers(1, &back);
 g_gl.ReadBuffer(GL_BACK);
 struct fmtv_gl_timing *tm = &g->tm;
 tm->interval = -1;
 tm->min_swap = tm->max_swap = -1;
 (void)g_egl.GetConfigAttrib(g->dpy, pick, EGL_MIN_SWAP_INTERVAL, &tm->min_swap);
 (void)g_egl.GetConfigAttrib(g->dpy, pick, EGL_MAX_SWAP_INTERVAL, &tm->max_swap);
 if (env_swap_interval() >= 0) { /* EGL cannot read the interval back: this is the one requested, if accepted */
  tm->interval = g_egl.SwapInterval && g_egl.SwapInterval(g->dpy, env_swap_interval()) == EGL_TRUE ? env_swap_interval() : -2;
  (void)g_egl.GetError();
 }
 tm->finish = g_gl.Finish && getenv("ALVIDAA_GPU_FINISH") && getenv("ALVIDAA_GPU_FINISH")[0] == '1';

 g_step = "direct-shaders";
 if (!g->prog_blit) {
  g->prog_blit = link_program(BLIT_VS, BLIT_FS);
  if (!g->prog_blit) return -2;
  g_gl.UseProgram(g->prog_blit);
  g_gl.Uniform1i(g_gl.GetUniformLocation(g->prog_blit, "uTex"), 0);
  g_gl.GenVertexArrays(1, &g->vao_blit);
 }
 GLenum e = g_gl.GetError();
 if (e != GL_NO_ERROR) {
  g_err = e;
  return -2;
 }
 g_step = "ok";
 return 0;
}

static int attach_window(struct fmtv_gl *g, void *native_window) {
 uint64_t start_t0 = tm_now();
 int rc = attach_window_untimed(g, native_window);
 g->tm.start_ns += tm_now() - start_t0;
 return rc;
}

int fmtv_gl_attach_window(struct fmtv_gl *g, void *native_window) {
 if (!g || g->failed || !native_window) return -2;
 if (g->win != EGL_NO_SURFACE) return 0;
 if (!g->initialized) {
  uint64_t start_t0 = tm_now();
  int ready = init_gl_resources(g);
  g->tm.start_ns += tm_now() - start_t0;
  if (!ready) return -2;
 }
 if (!ensure_current(g)) {
  g->failed = 1;
  return fail_egl("egl-current");
 }
 for (int drain = 0; g_gl.GetError() != GL_NO_ERROR; drain++) {
  if (drain >= 16) {
   g->failed = 1;
   return -2;
  }
 }
 if (attach_window(g, native_window) < 0) {
  g->failed = 1;
  return -2;
 }
 return 0;
}

int fmtv_gl_detach_window(struct fmtv_gl *g) {
 if (!g || g->win == EGL_NO_SURFACE) return 0;
 if (release_window(g)) return 0;
 g->failed = 1;
 return -2;
}

int fmtv_gl_present(struct fmtv_gl *g) {
 if (!g || g->failed || g->win == EGL_NO_SURFACE) return -2;
 if (g->win_info.buffer_age_ext) {
  EGLint age = 0;
  if (g_egl.QuerySurface(g->dpy, g->win, EGL_BUFFER_AGE_EXT, &age) == EGL_TRUE) {
   g->win_info.buffer_age = age;
  } else {
   g->win_info.buffer_age = -2; /* diagnostic only: the composite never reads the back buffer */
   (void)g_egl.GetError();
  }
 }
 uint64_t t0 = tm_now();
 if (g->tm.finish) g_gl.Finish(); /* debug: charges the queued scene to the scene, not to the pass */
 uint64_t t1 = tm_now();
 g->tm.finish_ns += t1 - t0;
 g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
 g_gl.Viewport(0, 0, WIDTH, HEIGHT);
 g_gl.Disable(GL_SCISSOR_TEST);
 g_gl.Disable(GL_BLEND);
 g_gl.UseProgram(g->prog_blit);
 g_gl.BindVertexArray(g->vao_blit);
 g_gl.ActiveTexture(GL_TEXTURE0);
 g_gl.BindTexture(GL_TEXTURE_2D, g->fbo_tex);
 g->active_tex0 = g->fbo_tex;
 g_gl.DrawArrays(GL_TRIANGLES, 0, 3);
 g_gl.BindVertexArray(0);
 g_gl.Enable(GL_BLEND);
 GLenum e = g_gl.GetError();
 if (e != GL_NO_ERROR) {
  g_step = "direct-composite";
  g_err = e;
  g->failed = 1;
  return -2;
 }
 if (g->test_fail_direct == 2) {
  g->test_fail_direct = 0;
  g_step = "egl-swap-test";
  g_err = 0;
  g->failed = 1;
  return -2;
 }
 if (g->tm.finish) g_gl.Finish();
 uint64_t t2 = tm_now();
 g->tm.pass_ns += t2 - t1;
 if (g_egl.SwapBuffers(g->dpy, g->win) != EGL_TRUE) {
  g->failed = 1;
  return fail_egl("egl-swap");
 }
 uint64_t swap_dt = tm_now() - t2;
 g->tm.swap_ns += swap_dt;
 if (swap_dt > g->tm.swap_max_ns) g->tm.swap_max_ns = swap_dt;
 if (!g->first_present_seen) {
  g->first_present_seen = 1;
  g->tm.upload_first_ns = g->tm.upload_ns;
 }
 g->swaps++;
 return 0;
}

void fmtv_gl_get_timing(const struct fmtv_gl *g, struct fmtv_gl_timing *out) {
 memset(out, 0, sizeof *out);
 out->interval = out->min_swap = out->max_swap = -1;
 if (g) *out = g->tm;
}

int fmtv_gl_window_info(const struct fmtv_gl *g, struct fmtv_gl_window_info *out) {
 if (!g || !out || g->win == EGL_NO_SURFACE) return 0;
 *out = g->win_info;
 return 1;
}

#ifdef FMTV_RASTER_TEST
void fmtv_gl_get_stats(const struct fmtv_gl *g, struct fmtv_gl_stats *out) {
 if (!out) return;
 memset(out, 0, sizeof *out);
 if (!g) return;
 out->active = (g->initialized && !g->failed) ? 1 : 0;
 out->frames_gpu = g->frames_gpu;
 out->tex_bytes = g->tex_bytes;
 out->tex_entries = g->tex_entries;
 out->glyph_entries = g->glyph_entries;
 out->atlas_gen = g->atlas_gen;
 out->last_draw_calls = g->last_draw_calls;
 out->last_readback_calls = g->last_readback_calls;
 out->last_readback_bytes = g->last_readback_bytes;
 out->direct = g->win != EGL_NO_SURFACE;
 out->swaps = g->swaps;
}

void fmtv_gl_test_arm_fail(struct fmtv_gl *g) {
 if (g) g->fail_next = 1;
}

void *fmtv_gl_test_pbuffer_window(void) {
 static char tag;
 return &tag;
}

void fmtv_gl_test_fail_direct(struct fmtv_gl *g, int where) {
 if (g) g->test_fail_direct = where;
}

int fmtv_gl_test_read_window(struct fmtv_gl *g, uint32_t *out) {
 if (!g || !out || g->win == EGL_NO_SURFACE || !ensure_current(g)) return -1;
 unsigned char *rgba = malloc((size_t)WIDTH * HEIGHT * 4u);
 if (!rgba) return -1;
 g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
 g_gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
 g_gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);
 g_gl.ReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
 int rc = g_gl.GetError() == GL_NO_ERROR ? 0 : -1;
 for (size_t y = 0; y < HEIGHT; y++) {
  const unsigned char *row = rgba + ((size_t)HEIGHT - 1u - y) * WIDTH * 4u;
  for (size_t x = 0; x < WIDTH; x++) {
   const unsigned char *p = row + x * 4u;
   out[y * WIDTH + x] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
  }
 }
 free(rgba);
 return rc;
}
#endif
