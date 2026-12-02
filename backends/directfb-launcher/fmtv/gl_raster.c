/* SPDX-License-Identifier: MIT
 * GLES 3.0/3.1 direct-to-window GPU backend for fmtv/raster.c.
 * Loads libEGL and libGLESv2 at runtime via dlopen (no compile-time GL headers or DT_NEEDED).
 * Draws every changed frame in full straight into the EGL window back buffer with tiny
 * branchless zero-discard shaders, 9-slice rounded-rect corners, a 1px-padded RGBA image atlas,
 * a batched R8 glyph atlas, and in-process glProgramBinary caching across suspends.
 */
#define _POSIX_C_SOURCE 200809L
#include "gl_raster.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WIDTH 1920
#define HEIGHT 1080

#define MAX_GL_TEX_BYTES (24u * 1024u * 1024u)
#define MAX_GL_TEX_ENTRIES 128u
#define TEX_BUCKETS 256u

#define MAX_GL_GLYPH_ENTRIES 2048u
#define GLYPH_BUCKETS 4096u
#define ATLAS_W 1024u
#define ATLAS_H 1024u

#define IMAGE_ATLAS_W 2048u
#define IMAGE_ATLAS_H 2048u
#define IMAGE_ATLAS_MAX 256u

#define MAX_FRAME_QUADS 4096u
#define MAX_SEGMENTS 512u

enum gl_prog_id {
 PROG_SOLID = 0,
 PROG_CORNER = 1,
 PROG_GLYPH = 2,
 PROG_IMAGE = 3,
 PROG_IMAGE_TINT = 4,
 PROG_IMAGE_ROUNDED = 5,
 PROG_COUNT = 6
};

/* Minimal EGL / GLES3 types and constants (Khronos ABI, no compile-time GL headers). */
typedef int32_t EGLint;
typedef unsigned int EGLBoolean;
typedef unsigned int EGLenum;
typedef void *EGLDisplay;
typedef void *EGLContext;
typedef void *EGLSurface;
typedef void *EGLConfig;
typedef void (*EGLFunc)(void);

typedef unsigned int GLenum;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLuint;
typedef float GLfloat;
typedef char GLchar;
typedef intptr_t GLsizeiptr;

#define EGL_FALSE 0u
#define EGL_TRUE 1u
#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_NO_CONTEXT ((EGLContext)0)
#define EGL_NO_SURFACE ((EGLSurface)0)
#define EGL_NONE 0x3038
#define EGL_EXTENSIONS 0x3055
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DDu
#define EGL_PLATFORM_DFB_MALI 0x3FF1u
#define EGL_ALPHA_SIZE 0x3021
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_CONFIG_ID 0x3028
#define EGL_SURFACE_TYPE 0x3033
#define EGL_MIN_SWAP_INTERVAL 0x303B
#define EGL_MAX_SWAP_INTERVAL 0x303C
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_PBUFFER_BIT 0x0001
#define EGL_WINDOW_BIT 0x0004
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_HEIGHT 0x3056
#define EGL_WIDTH 0x3057
#define EGL_SWAP_BEHAVIOR 0x3093

#define GL_NO_ERROR 0u
#define GL_FALSE 0u
#define GL_TRUE 1u
#define GL_ZERO 0u
#define GL_ONE 1u
#define GL_ONE_MINUS_SRC_ALPHA 0x0303u
#define GL_TRIANGLES 0x0004u
#define GL_CULL_FACE 0x0B44u
#define GL_DEPTH_TEST 0x0B71u
#define GL_STENCIL_TEST 0x0B90u
#define GL_DITHER 0x0BD0u
#define GL_BLEND 0x0BE2u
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
#define GL_CLAMP_TO_EDGE 0x812Fu
#define GL_MAJOR_VERSION 0x821Bu
#define GL_MINOR_VERSION 0x821Cu
#define GL_R8 0x8229u
#define GL_PROGRAM_BINARY_RETRIEVABLE_HINT 0x8257u
#define GL_PROGRAM_BINARY_LENGTH 0x8741u
#define GL_TEXTURE0 0x84C0u
#define GL_TEXTURE1 0x84C1u
#define GL_ARRAY_BUFFER 0x8892u
#define GL_ELEMENT_ARRAY_BUFFER 0x8893u
#define GL_STREAM_DRAW 0x88E0u
#define GL_STATIC_DRAW 0x88E4u
#define GL_FRAGMENT_SHADER 0x8B30u
#define GL_VERTEX_SHADER 0x8B31u
#define GL_COMPILE_STATUS 0x8B81u
#define GL_LINK_STATUS 0x8B82u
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
 EGLBoolean (*ChooseConfig)(EGLDisplay dpy, const EGLint *attrib_list, EGLConfig *configs, EGLint config_size, EGLint *num_config);
 EGLBoolean (*GetConfigAttrib)(EGLDisplay dpy, EGLConfig config, EGLint attribute, EGLint *value);
 EGLSurface (*CreateWindowSurface)(EGLDisplay dpy, EGLConfig config, void *win, const EGLint *attrib_list);
 EGLSurface (*CreatePbufferSurface)(EGLDisplay dpy, EGLConfig config, const EGLint *attrib_list);
 EGLBoolean (*DestroySurface)(EGLDisplay dpy, EGLSurface surface);
 EGLBoolean (*QuerySurface)(EGLDisplay dpy, EGLSurface surface, EGLint attribute, EGLint *value);
 EGLBoolean (*SwapBuffers)(EGLDisplay dpy, EGLSurface surface);
 /* Optional. */
 EGLBoolean (*SwapInterval)(EGLDisplay dpy, EGLint interval);
};

struct gl_api {
 GLenum (*GetError)(void);
 void (*GetIntegerv)(GLenum pname, GLint *data);
 void (*Enable)(GLenum cap);
 void (*Disable)(GLenum cap);
 void (*Viewport)(GLint x, GLint y, GLsizei width, GLsizei height);
 void (*ClearColor)(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
 void (*Clear)(GLbitfield mask);
 void (*BlendFuncSeparate)(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
 void (*PixelStorei)(GLenum pname, GLint param);
 void (*GenTextures)(GLsizei n, GLuint *textures);
 void (*DeleteTextures)(GLsizei n, const GLuint *textures);
 void (*BindTexture)(GLenum target, GLuint texture);
 void (*ActiveTexture)(GLenum texture);
 void (*TexParameteri)(GLenum target, GLenum pname, GLint param);
 void (*TexStorage2D)(GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height);
 void (*TexSubImage2D)(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels);
 void (*BindFramebuffer)(GLenum target, GLuint framebuffer);
 void (*DrawBuffers)(GLsizei n, const GLenum *bufs);
 void (*ReadBuffer)(GLenum src);
 GLuint (*CreateShader)(GLenum type);
 void (*DeleteShader)(GLuint shader);
 void (*ShaderSource)(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length);
 void (*CompileShader)(GLuint shader);
 void (*GetShaderiv)(GLuint shader, GLenum pname, GLint *params);
 GLuint (*CreateProgram)(void);
 void (*DeleteProgram)(GLuint program);
 void (*AttachShader)(GLuint program, GLuint shader);
 void (*LinkProgram)(GLuint program);
 void (*GetProgramiv)(GLuint program, GLenum pname, GLint *params);
 void (*UseProgram)(GLuint program);
 GLint (*GetUniformLocation)(GLuint program, const GLchar *name);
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
 void (*EnableVertexAttribArray)(GLuint index);
 void (*VertexAttribPointer)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);
 void (*DrawElements)(GLenum mode, GLsizei count, GLenum type, const void *indices);
 /* Optional. */
 void (*Finish)(void);
 void (*ProgramParameteri)(GLuint program, GLenum pname, GLint value);
 void (*GetProgramBinary)(GLuint program, GLsizei bufSize, GLsizei *length, GLenum *binaryFormat, void *binary);
 void (*ProgramBinary)(GLuint program, GLenum binaryFormat, const void *binary, GLsizei length);
#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
 void (*ReadPixels)(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels);
#endif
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

/* Linked program binaries kept in process memory (no EGL/GL objects) so reopening the renderer
 * after a suspend skips shader compilation. Drawing thread only. */
struct gl_prog_binary {
 void *data;
 GLsizei len;
 GLenum format;
};
static struct gl_prog_binary g_prog_bins[PROG_COUNT];

struct gl_tex_entry {
 struct gl_tex_entry *prev, *next, *hnext;
 uint64_t hash;
 char name[90];
 int is_photo;
 struct fmtv_gl_photo_sig psig;
 uint32_t sw, sh;
 int opaque;
 size_t bytes;
 GLuint tex;      /* own texture, or 0 when the image sits in the image atlas */
 uint16_t ax, ay; /* inner pixel origin when tex == 0 (1px clamp border around it) */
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

/* Compact 24-byte vertex shared by all specialized shaders.
 * - PROG_SOLID: pos + color (premultiplied)
 * - PROG_CORNER: pos + uv (local dx,dy from arc center) + param (radius) + color (premultiplied)
 * - PROG_GLYPH: pos + uv (atlas) + color (premultiplied)
 * - PROG_IMAGE / PROG_IMAGE_TINT / PROG_IMAGE_ROUNDED: pos + uv + color */
struct gl_vertex {
 float pos[2];
 float uv[2];
 float param;
 uint8_t color[4];
};

struct gl_segment {
 unsigned first, count;
 GLuint image_tex;
 uint8_t prog;
 uint8_t blend;
};

struct fmtv_gl {
 void *cb_ctx;
 unsigned axes_mask;
 fmtv_gl_load_fra1_fn load_fra1;
 fmtv_gl_render_glyph_fn render_glyph;

 int initialized;
 int failed;
 int in_frame;

 EGLDisplay dpy;
 EGLContext ctx;
 EGLSurface win;
 struct fmtv_gl_window_info win_info;
 struct fmtv_gl_timing tm;

 GLuint progs[PROG_COUNT];
 GLint u_round_rect, u_round_radius, u_round_mode;
 GLuint vao, vbo, ibo;
 GLuint glyph_tex;
 uint8_t *glyph_shadow; /* CPU copy of the R8 atlas: glyphs copy here and upload once per submit */
 unsigned dirty_x0, dirty_y0, dirty_x1, dirty_y1;
 GLuint image_atlas_tex;
 unsigned ishelf_x, ishelf_y, ishelf_h;
 unsigned image_atlas_reset_frame;
 unsigned char *pad_buf;
 size_t pad_cap;

 struct gl_vertex *verts;
 unsigned quads;
 struct gl_segment segments[MAX_SEGMENTS];
 unsigned segment_count;
 GLuint bound_image_tex;
 int bound_prog;
 int blend_enabled;

 struct gl_tex_entry *tex_head, *tex_tail, *tex_buckets[TEX_BUCKETS];
 size_t tex_bytes;
 unsigned tex_entries;

 struct gl_glyph_entry *glyph_head, *glyph_tail, *glyph_buckets[GLYPH_BUCKETS];
 unsigned glyph_entries;
 unsigned shelf_x, shelf_y, shelf_h;

 unsigned frames_gpu, swaps, atlas_gen, image_atlas_gen, last_draw_calls, frame_draw_calls;
#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
 uint32_t *capture;
#endif
#ifdef FMTV_RASTER_TEST
 int test_fail;
#endif
};

static int g_gl_major = 0;
static int g_gl_minor = 0;
static const char *g_step = "uninitialized";
static unsigned g_err = 0;

static uint64_t tm_now(void) {
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC, &t);
 return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

#ifdef FMTV_RASTER_TEST
static struct fmtv_gl_counts g_cnt;
static struct gl_api g_gl_real;

static void cnt_Enable(GLenum cap) { g_cnt.state_calls++; g_gl_real.Enable(cap); }
static void cnt_Disable(GLenum cap) { g_cnt.state_calls++; g_gl_real.Disable(cap); }
static void cnt_Viewport(GLint x, GLint y, GLsizei w, GLsizei h) { g_cnt.state_calls++; g_gl_real.Viewport(x, y, w, h); }
static void cnt_Clear(GLbitfield m) { g_cnt.clears++; g_gl_real.Clear(m); }
static void cnt_BlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { g_cnt.state_calls++; g_gl_real.BlendFuncSeparate(a, b, c, d); }
static void cnt_PixelStorei(GLenum p, GLint v) { g_cnt.state_calls++; g_gl_real.PixelStorei(p, v); }
static void cnt_BindTexture(GLenum t, GLuint x) { g_cnt.state_calls++; g_gl_real.BindTexture(t, x); }
static void cnt_ActiveTexture(GLenum t) { g_cnt.state_calls++; g_gl_real.ActiveTexture(t); }
static void cnt_TexParameteri(GLenum t, GLenum p, GLint v) { g_cnt.state_calls++; g_gl_real.TexParameteri(t, p, v); }
static void cnt_TexStorage2D(GLenum t, GLsizei l, GLenum i, GLsizei w, GLsizei h) { g_cnt.tex_allocs++; g_gl_real.TexStorage2D(t, l, i, w, h); }
static void cnt_TexSubImage2D(GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *p) {
 g_cnt.tex_uploads++;
 g_cnt.tex_upload_bytes += (uint64_t)w * (uint64_t)h * (f == GL_RED ? 1u : 4u);
 g_gl_real.TexSubImage2D(t, l, x, y, w, h, f, ty, p);
}
static void cnt_BindFramebuffer(GLenum t, GLuint f) { g_cnt.state_calls++; g_gl_real.BindFramebuffer(t, f); }
static void cnt_CompileShader(GLuint s) { g_cnt.shader_compiles++; g_gl_real.CompileShader(s); }
static void cnt_UseProgram(GLuint p) { g_cnt.state_calls++; g_gl_real.UseProgram(p); }
static void cnt_Uniform1i(GLint l, GLint v) { g_cnt.state_calls++; g_gl_real.Uniform1i(l, v); }
static void cnt_Uniform1f(GLint l, GLfloat v) { g_cnt.state_calls++; g_gl_real.Uniform1f(l, v); }
static void cnt_Uniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { g_cnt.state_calls++; g_gl_real.Uniform4f(l, a, b, c, d); }
static void cnt_BindVertexArray(GLuint a) { g_cnt.state_calls++; g_gl_real.BindVertexArray(a); }
static void cnt_BindBuffer(GLenum t, GLuint b) { g_cnt.state_calls++; g_gl_real.BindBuffer(t, b); }
static void cnt_BufferData(GLenum t, GLsizeiptr s, const void *d, GLenum u) {
 g_cnt.buffer_uploads++;
 if (s > 0) g_cnt.buffer_upload_bytes += (uint64_t)s;
 g_gl_real.BufferData(t, s, d, u);
}
static void cnt_DrawElements(GLenum m, GLsizei c, GLenum t, const void *i) { g_cnt.draw_calls++; g_gl_real.DrawElements(m, c, t, i); }
static void cnt_ReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void *p) {
 g_cnt.readbacks++;
 g_cnt.readback_bytes += (uint64_t)w * (uint64_t)h * 4u;
 g_gl_real.ReadPixels(x, y, w, h, f, t, p);
}

static void install_counting(void) {
 g_gl_real = g_gl;
 g_gl.Enable = cnt_Enable;
 g_gl.Disable = cnt_Disable;
 g_gl.Viewport = cnt_Viewport;
 g_gl.Clear = cnt_Clear;
 g_gl.BlendFuncSeparate = cnt_BlendFuncSeparate;
 g_gl.PixelStorei = cnt_PixelStorei;
 g_gl.BindTexture = cnt_BindTexture;
 g_gl.ActiveTexture = cnt_ActiveTexture;
 g_gl.TexParameteri = cnt_TexParameteri;
 g_gl.TexStorage2D = cnt_TexStorage2D;
 g_gl.TexSubImage2D = cnt_TexSubImage2D;
 g_gl.BindFramebuffer = cnt_BindFramebuffer;
 g_gl.CompileShader = cnt_CompileShader;
 g_gl.UseProgram = cnt_UseProgram;
 g_gl.Uniform1i = cnt_Uniform1i;
 g_gl.Uniform1f = cnt_Uniform1f;
 g_gl.Uniform4f = cnt_Uniform4f;
 g_gl.BindVertexArray = cnt_BindVertexArray;
 g_gl.BindBuffer = cnt_BindBuffer;
 g_gl.BufferData = cnt_BufferData;
 g_gl.DrawElements = cnt_DrawElements;
 g_gl.ReadPixels = cnt_ReadPixels;
}

void fmtv_gl_test_counts(struct fmtv_gl_counts *out) {
 if (out) *out = g_cnt;
}
#define COUNT(field, delta) (g_cnt.field += (delta))
#else
#define COUNT(field, delta) ((void)0)
#endif

/* ---- Hashing & LRU Helpers ---- */

static uint64_t fnv_init(void) { return 14695981039346656037ULL; }
static uint64_t fnv_add(uint64_t h, const void *data, size_t len) {
 const unsigned char *p = (const unsigned char *)data;
 for (size_t i = 0; i < len; i++) {
  h ^= (uint64_t)p[i];
  h *= 1099511628211ULL;
 }
 return h;
}

static uint64_t hash_tex_key(const char *name, int is_photo) {
 uint64_t h = fnv_init();
 h = fnv_add(h, &is_photo, sizeof is_photo);
 h = fnv_add(h, name, strlen(name));
 return h;
}

static uint64_t hash_glyph_key(uint8_t font, uint32_t size, uint32_t eff_weight, uint32_t glyph_id) {
 uint64_t h = fnv_init();
 h = fnv_add(h, &font, sizeof font);
 h = fnv_add(h, &size, sizeof size);
 h = fnv_add(h, &eff_weight, sizeof eff_weight);
 h = fnv_add(h, &glyph_id, sizeof glyph_id);
 return h;
}

static int gl_psig_equal(const struct fmtv_gl_photo_sig *a, const struct fmtv_gl_photo_sig *b) {
 if (!a || !b) return 0;
 if (a->images_gen != b->images_gen || a->valid != b->valid) return 0;
 if (!a->valid) return 1;
 return a->dev == b->dev && a->ino == b->ino && a->size == b->size &&
        a->mtime_sec == b->mtime_sec && a->mtime_nsec == b->mtime_nsec &&
        a->ctime_sec == b->ctime_sec && a->ctime_nsec == b->ctime_nsec;
}

#define GL_LRU_UNLINK(head, tail, node) \
 do { \
  if ((node)->prev) (node)->prev->next = (node)->next; \
  else (head) = (node)->next; \
  if ((node)->next) (node)->next->prev = (node)->prev; \
  else (tail) = (node)->prev; \
  (node)->prev = (node)->next = NULL; \
 } while (0)

#define GL_LRU_PUSH_HEAD(head, tail, node) \
 do { \
  (node)->prev = NULL; \
  (node)->next = (head); \
  if (head) (head)->prev = (node); \
  else (tail) = (node); \
  (head) = (node); \
 } while (0)

#define GL_LRU_TOUCH(head, tail, node) \
 do { \
  if ((head) != (node)) { \
   GL_LRU_UNLINK(head, tail, node); \
   GL_LRU_PUSH_HEAD(head, tail, node); \
  } \
 } while (0)

static int env_swap_interval(void) {
 const char *v = getenv("ALVIDAA_GPU_SWAP_INTERVAL");
 return v && v[0] >= '0' && v[0] <= '9' && !v[1] ? v[0] - '0' : -1;
}

static int has_ext(const char *exts, const char *name) {
 if (!exts || !name) return 0;
 size_t n = strlen(name);
 const char *p = exts;
 while ((p = strstr(p, name)) != NULL) {
  int left_ok = (p == exts || p[-1] == ' ');
  int right_ok = (p[n] == '\0' || p[n] == ' ');
  if (left_ok && right_ok) return 1;
  p += n;
 }
 return 0;
}

/* ---- Dynamic Loader & Shared EGL Display ---- */

static int load_gl_sym(void *lib, const char *name, void *dst, size_t sz) {
 void *sym = dlsym(lib, name);
 if (!sym && g_egl.GetProcAddress) {
  EGLFunc fn = g_egl.GetProcAddress(name);
  if (fn) {
   memcpy(dst, &fn, sz);
   return 1;
  }
  return 0;
 }
 if (!sym) return 0;
 memcpy(dst, &sym, sz);
 return 1;
}

static int load_libs_locked(void) {
 if (g_loader_tried) return g_loader_ok;
 g_loader_tried = 1;
 g_loader_ok = 0;

 g_step = "dlopen";
 /* Never dlclose: vendor Mali callbacks may outlive transient tears; RTLD_GLOBAL lets Mali
  * split EGL/GLES DSOs resolve internal symbols. */
 g_lib_egl = dlopen("/vendor/lib/libEGL.so", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_egl) g_lib_egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
 g_lib_gles = dlopen("/vendor/lib/libGLESv2.so", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_gles) g_lib_gles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_GLOBAL);
 if (!g_lib_egl || !g_lib_gles) return 0;

#define LOAD_EGL(field, symname) \
 do { \
  void *sym = dlsym(g_lib_egl, symname); \
  if (!sym) return 0; \
  memcpy(&g_egl.field, &sym, sizeof g_egl.field); \
 } while (0)

 g_step = "egl-symbols";
 LOAD_EGL(GetError, "eglGetError");
 LOAD_EGL(QueryString, "eglQueryString");
 LOAD_EGL(GetProcAddress, "eglGetProcAddress");
 LOAD_EGL(Initialize, "eglInitialize");
 LOAD_EGL(Terminate, "eglTerminate");
 LOAD_EGL(BindAPI, "eglBindAPI");
 LOAD_EGL(CreateContext, "eglCreateContext");
 LOAD_EGL(DestroyContext, "eglDestroyContext");
 LOAD_EGL(MakeCurrent, "eglMakeCurrent");
 LOAD_EGL(GetCurrentContext, "eglGetCurrentContext");
 LOAD_EGL(ChooseConfig, "eglChooseConfig");
 LOAD_EGL(GetConfigAttrib, "eglGetConfigAttrib");
 LOAD_EGL(CreateWindowSurface, "eglCreateWindowSurface");
 LOAD_EGL(CreatePbufferSurface, "eglCreatePbufferSurface");
 LOAD_EGL(DestroySurface, "eglDestroySurface");
 LOAD_EGL(QuerySurface, "eglQuerySurface");
 LOAD_EGL(SwapBuffers, "eglSwapBuffers");
 {
  void *sym = dlsym(g_lib_egl, "eglSwapInterval");
  if (sym) memcpy(&g_egl.SwapInterval, &sym, sizeof g_egl.SwapInterval);
 }

 g_step = "egl-platform";
 const char *client_exts = g_egl.QueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
 if (!has_ext(client_exts, "EGL_EXT_platform_base")) return 0;
 if (has_ext(client_exts, "EGL_MST_platform_directfb")) {
  g_egl_platform = EGL_PLATFORM_DFB_MALI;
 } else if (has_ext(client_exts, "EGL_MESA_platform_surfaceless")) {
  g_egl_platform = EGL_PLATFORM_SURFACELESS_MESA;
 } else {
  return 0;
 }

 g_step = "egl-get-platform";
 {
  EGLFunc fn = g_egl.GetProcAddress("eglGetPlatformDisplayEXT");
  if (fn) memcpy(&g_egl.GetPlatformDisplayEXT, &fn, sizeof g_egl.GetPlatformDisplayEXT);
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
 LOAD_GL(ClearColor, "glClearColor");
 LOAD_GL(Clear, "glClear");
 LOAD_GL(BlendFuncSeparate, "glBlendFuncSeparate");
 LOAD_GL(PixelStorei, "glPixelStorei");
 LOAD_GL(GenTextures, "glGenTextures");
 LOAD_GL(DeleteTextures, "glDeleteTextures");
 LOAD_GL(BindTexture, "glBindTexture");
 LOAD_GL(ActiveTexture, "glActiveTexture");
 LOAD_GL(TexParameteri, "glTexParameteri");
 LOAD_GL(TexStorage2D, "glTexStorage2D");
 LOAD_GL(TexSubImage2D, "glTexSubImage2D");
 LOAD_GL(BindFramebuffer, "glBindFramebuffer");
 LOAD_GL(DrawBuffers, "glDrawBuffers");
 LOAD_GL(ReadBuffer, "glReadBuffer");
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
 LOAD_GL(EnableVertexAttribArray, "glEnableVertexAttribArray");
 LOAD_GL(VertexAttribPointer, "glVertexAttribPointer");
 LOAD_GL(DrawElements, "glDrawElements");
 (void)load_gl_sym(g_lib_gles, "glFinish", &g_gl.Finish, sizeof g_gl.Finish);
 (void)load_gl_sym(g_lib_gles, "glProgramParameteri", &g_gl.ProgramParameteri, sizeof g_gl.ProgramParameteri);
 (void)load_gl_sym(g_lib_gles, "glGetProgramBinary", &g_gl.GetProgramBinary, sizeof g_gl.GetProgramBinary);
 (void)load_gl_sym(g_lib_gles, "glProgramBinary", &g_gl.ProgramBinary, sizeof g_gl.ProgramBinary);

#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
 LOAD_GL(ReadPixels, "glReadPixels");
#endif
#undef LOAD_EGL
#undef LOAD_GL

#ifdef FMTV_RASTER_TEST
 install_counting();
#endif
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
   g_err = (unsigned)g_egl.GetError();
   pthread_mutex_unlock(&g_egl_mu);
   return EGL_NO_DISPLAY;
  }
  EGLint major = 0, minor = 0;
  g_step = "egl-init";
  if (g_egl.Initialize(dpy, &major, &minor) != EGL_TRUE) {
   g_err = (unsigned)g_egl.GetError();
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

/* eglTerminate when the last raster closes: nothing EGL survives a suspend (the launcher then
 * releases its IDirectFB, and the vendor platform display may hold DirectFB state). */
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

static int fail_gl(struct fmtv_gl *g, const char *step, GLenum err) {
 g_step = step;
 g_err = err;
 g->failed = 1;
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

/* ---- Specialized Branchless, Zero-Discard Shaders ---- */

static const char *VS_SOLID =
 "#version 300 es\n"
 "precision highp float;\n"
 "layout(location = 0) in vec2 aPos;\n"
 "layout(location = 3) in vec4 aColor;\n"
 "out mediump vec4 vColor;\n"
 "void main() {\n"
 " gl_Position = vec4(aPos.x * (2.0 / 1920.0) - 1.0, 1.0 - aPos.y * (2.0 / 1080.0), 0.0, 1.0);\n"
 " vColor = aColor;\n"
 "}\n";

static const char *FS_SOLID =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in vec4 vColor;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " fragColor = vColor;\n"
 "}\n";

static const char *VS_CORNER =
 "#version 300 es\n"
 "precision highp float;\n"
 "layout(location = 0) in vec2 aPos;\n"
 "layout(location = 1) in vec2 aUV;\n"
 "layout(location = 2) in float aParam;\n"
 "layout(location = 3) in vec4 aColor;\n"
 "out vec2 vLocal;\n"
 "flat out mediump float vRadius;\n"
 "out mediump vec4 vColor;\n"
 "void main() {\n"
 " gl_Position = vec4(aPos.x * (2.0 / 1920.0) - 1.0, 1.0 - aPos.y * (2.0 / 1080.0), 0.0, 1.0);\n"
 " vLocal = aUV;\n"
 " vRadius = aParam;\n"
 " vColor = aColor;\n"
 "}\n";

static const char *FS_CORNER =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in highp vec2 vLocal;\n"
 "flat in float vRadius;\n"
 "in vec4 vColor;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " float cov = clamp(0.5 - (length(vLocal) - vRadius), 0.0, 1.0);\n"
 " fragColor = vColor * cov;\n"
 "}\n";

static const char *VS_TEX =
 "#version 300 es\n"
 "precision highp float;\n"
 "layout(location = 0) in vec2 aPos;\n"
 "layout(location = 1) in vec2 aUV;\n"
 "layout(location = 3) in vec4 aColor;\n"
 "out vec2 vUV;\n"
 "out mediump vec4 vColor;\n"
 "void main() {\n"
 " gl_Position = vec4(aPos.x * (2.0 / 1920.0) - 1.0, 1.0 - aPos.y * (2.0 / 1080.0), 0.0, 1.0);\n"
 " vUV = aUV;\n"
 " vColor = aColor;\n"
 "}\n";

static const char *FS_GLYPH =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in highp vec2 vUV;\n"
 "in vec4 vColor;\n"
 "uniform sampler2D uGlyphs;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " fragColor = vColor * texture(uGlyphs, vUV).r;\n"
 "}\n";

static const char *FS_IMAGE =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in highp vec2 vUV;\n"
 "in vec4 vColor;\n"
 "uniform sampler2D uImage;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " fragColor = texture(uImage, vUV).bgra * vColor.a;\n"
 "}\n";

static const char *FS_IMAGE_TINT =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in highp vec2 vUV;\n"
 "in vec4 vColor;\n"
 "uniform sampler2D uImage;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " fragColor = vColor * texture(uImage, vUV).a;\n"
 "}\n";

static const char *VS_IMAGE_ROUNDED =
 "#version 300 es\n"
 "precision highp float;\n"
 "layout(location = 0) in vec2 aPos;\n"
 "layout(location = 1) in vec2 aUV;\n"
 "layout(location = 3) in vec4 aColor;\n"
 "uniform vec4 uRect;\n"
 "out vec2 vUV;\n"
 "out vec2 vLocal;\n"
 "out mediump vec4 vColor;\n"
 "void main() {\n"
 " gl_Position = vec4(aPos.x * (2.0 / 1920.0) - 1.0, 1.0 - aPos.y * (2.0 / 1080.0), 0.0, 1.0);\n"
 " vUV = aUV;\n"
 " vLocal = aPos - uRect.xy;\n"
 " vColor = aColor;\n"
 "}\n";

static const char *FS_IMAGE_ROUNDED =
 "#version 300 es\n"
 "precision mediump float;\n"
 "in highp vec2 vUV;\n"
 "in highp vec2 vLocal;\n"
 "in vec4 vColor;\n"
 "uniform sampler2D uImage;\n"
 "uniform highp vec4 uRect;\n"
 "uniform float uRadius;\n"
 "uniform int uImgMode;\n"
 "out vec4 fragColor;\n"
 "void main() {\n"
 " highp vec2 halfSz = uRect.zw * 0.5;\n"
 " highp vec2 q = abs(vLocal - halfSz) - (halfSz - vec2(uRadius));\n"
 " float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uRadius;\n"
 " float cov = clamp(0.5 - dist, 0.0, 1.0);\n"
 " vec4 tex = texture(uImage, vUV).bgra;\n"
 " vec4 col = (uImgMode == 1) ? (vColor * tex.a) : (tex * vColor.a);\n"
 " fragColor = col * cov;\n"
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

static int linked(GLuint prog) {
 GLint ok = 0;
 g_gl.GetProgramiv(prog, GL_LINK_STATUS, &ok);
 return ok != 0;
}

static void keep_program_binary(enum gl_prog_id id, GLuint prog) {
 struct gl_prog_binary *b = &g_prog_bins[id];
 if (b->data || !g_gl.GetProgramBinary) return;
 GLint len = 0;
 g_gl.GetProgramiv(prog, GL_PROGRAM_BINARY_LENGTH, &len);
 if (len <= 0 || len > 4 * 1024 * 1024) {
  (void)g_gl.GetError();
  return;
 }
 void *buf = malloc((size_t)len);
 if (!buf) return;
 GLsizei got = 0;
 GLenum format = 0;
 g_gl.GetProgramBinary(prog, len, &got, &format, buf);
 if (g_gl.GetError() != GL_NO_ERROR || got <= 0 || got > len) {
  free(buf);
  return;
 }
 b->data = buf;
 b->len = got;
 b->format = format;
}

static GLuint make_program(enum gl_prog_id id, const char *vs_src, const char *fs_src) {
 struct gl_prog_binary *b = &g_prog_bins[id];
 GLuint prog = g_gl.CreateProgram();
 if (!prog) return 0;
 if (b->data && g_gl.ProgramBinary) {
  g_gl.ProgramBinary(prog, b->format, b->data, b->len);
  if (g_gl.GetError() == GL_NO_ERROR && linked(prog)) {
#ifdef FMTV_RASTER_TEST
   g_cnt.program_binaries++;
#endif
   return prog;
  }
  free(b->data);
  b->data = NULL;
  b->len = 0;
  g_gl.DeleteProgram(prog);
  prog = g_gl.CreateProgram();
  if (!prog) return 0;
 }
 GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
 GLuint fs = vs ? compile_shader(GL_FRAGMENT_SHADER, fs_src) : 0;
 if (!vs || !fs) {
  if (vs) g_gl.DeleteShader(vs);
  g_gl.DeleteProgram(prog);
  return 0;
 }
 if (g_gl.ProgramParameteri) g_gl.ProgramParameteri(prog, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, (GLint)GL_TRUE);
 g_gl.AttachShader(prog, vs);
 g_gl.AttachShader(prog, fs);
 g_gl.LinkProgram(prog);
 g_gl.DeleteShader(vs);
 g_gl.DeleteShader(fs);
 if (!linked(prog)) {
  g_gl.DeleteProgram(prog);
  return 0;
 }
 (void)g_gl.GetError();
 keep_program_binary(id, prog);
 return prog;
}

static int ensure_rounded_image_prog(struct fmtv_gl *g) {
 if (g->progs[PROG_IMAGE_ROUNDED]) return 1;
 GLuint prog = make_program(PROG_IMAGE_ROUNDED, VS_IMAGE_ROUNDED, FS_IMAGE_ROUNDED);
 if (!prog) return 0;
 g->progs[PROG_IMAGE_ROUNDED] = prog;
 g_gl.UseProgram(prog);
 g->bound_prog = PROG_IMAGE_ROUNDED;
 g_gl.Uniform1i(g_gl.GetUniformLocation(prog, "uImage"), 1);
 g->u_round_rect = g_gl.GetUniformLocation(prog, "uRect");
 g->u_round_radius = g_gl.GetUniformLocation(prog, "uRadius");
 g->u_round_mode = g_gl.GetUniformLocation(prog, "uImgMode");
 return 1;
}

static void vertex_attrib(GLuint loc, GLint comps, GLenum type, size_t offset) {
 g_gl.EnableVertexAttribArray(loc);
 g_gl.VertexAttribPointer(loc, comps, type, type == GL_UNSIGNED_BYTE ? (GLboolean)GL_TRUE : (GLboolean)GL_FALSE,
                          (GLsizei)sizeof(struct gl_vertex), (const void *)(uintptr_t)offset);
}

static void texture_params(GLint filter) {
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
 g_gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static int init_gl_resources(struct fmtv_gl *g) {
 if (g->initialized) return 1;
 if (g->failed) return 0;

 g->dpy = acquire_egl_display();
 if (g->dpy == EGL_NO_DISPLAY) goto fail;
 g_step = "egl-context";
 if (g_egl.BindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) goto fail_egl_err;
 {
  const EGLint attr_31[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE};
  const EGLint attr_30[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
  g->ctx = g_egl.CreateContext(g->dpy, NULL, EGL_NO_CONTEXT, attr_31);
  if (g->ctx == EGL_NO_CONTEXT) g->ctx = g_egl.CreateContext(g->dpy, NULL, EGL_NO_CONTEXT, attr_30);
  if (g->ctx == EGL_NO_CONTEXT) goto fail_egl_err;
 }
 g_step = "egl-current";
 if (g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, g->ctx) != EGL_TRUE) goto fail_egl_err;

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

 g_step = "shaders";
 g->progs[PROG_SOLID] = make_program(PROG_SOLID, VS_SOLID, FS_SOLID);
 g->progs[PROG_CORNER] = make_program(PROG_CORNER, VS_CORNER, FS_CORNER);
 g->progs[PROG_GLYPH] = make_program(PROG_GLYPH, VS_TEX, FS_GLYPH);
 g->progs[PROG_IMAGE] = make_program(PROG_IMAGE, VS_TEX, FS_IMAGE);
 g->progs[PROG_IMAGE_TINT] = make_program(PROG_IMAGE_TINT, VS_TEX, FS_IMAGE_TINT);
 if (!g->progs[PROG_SOLID] || !g->progs[PROG_CORNER] || !g->progs[PROG_GLYPH] ||
     !g->progs[PROG_IMAGE] || !g->progs[PROG_IMAGE_TINT]) goto fail;

 g_step = "gl-resources";
 g->verts = malloc((size_t)MAX_FRAME_QUADS * 4u * sizeof *g->verts);
 g->glyph_shadow = calloc((size_t)ATLAS_W * ATLAS_H, 1);
 if (!g->verts || !g->glyph_shadow) goto fail;

 g_gl.UseProgram(g->progs[PROG_GLYPH]);
 g_gl.Uniform1i(g_gl.GetUniformLocation(g->progs[PROG_GLYPH], "uGlyphs"), 0);
 g_gl.UseProgram(g->progs[PROG_IMAGE]);
 g_gl.Uniform1i(g_gl.GetUniformLocation(g->progs[PROG_IMAGE], "uImage"), 1);
 g_gl.UseProgram(g->progs[PROG_IMAGE_TINT]);
 g_gl.Uniform1i(g_gl.GetUniformLocation(g->progs[PROG_IMAGE_TINT], "uImage"), 1);
 g->bound_prog = PROG_IMAGE_TINT;

 g_gl.GenTextures(1, &g->glyph_tex);
 g_gl.ActiveTexture(GL_TEXTURE0);
 g_gl.BindTexture(GL_TEXTURE_2D, g->glyph_tex);
 texture_params(GL_NEAREST);
 g_gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_R8, (GLsizei)ATLAS_W, (GLsizei)ATLAS_H);
 g->shelf_x = 1;
 g->shelf_y = 1;
 g->shelf_h = 0;
 g->dirty_x0 = g->dirty_y0 = ATLAS_W;
 g->dirty_x1 = g->dirty_y1 = 0;
 g_gl.ActiveTexture(GL_TEXTURE1); /* stays active: image textures bind here */

 g_gl.GenVertexArrays(1, &g->vao);
 g_gl.BindVertexArray(g->vao);
 g_gl.GenBuffers(1, &g->vbo);
 g_gl.GenBuffers(1, &g->ibo);
 g_gl.BindBuffer(GL_ARRAY_BUFFER, g->vbo);
 {
  uint16_t *indices = malloc((size_t)MAX_FRAME_QUADS * 6u * sizeof(uint16_t));
  if (!indices) goto fail;
  for (unsigned q = 0; q < MAX_FRAME_QUADS; q++) {
   uint16_t base = (uint16_t)(q * 4u);
   indices[q * 6u + 0u] = base;
   indices[q * 6u + 1u] = (uint16_t)(base + 1u);
   indices[q * 6u + 2u] = (uint16_t)(base + 2u);
   indices[q * 6u + 3u] = base;
   indices[q * 6u + 4u] = (uint16_t)(base + 2u);
   indices[q * 6u + 5u] = (uint16_t)(base + 3u);
  }
  g_gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, g->ibo);
  g_gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(MAX_FRAME_QUADS * 6u * sizeof(uint16_t)),
                  indices, GL_STATIC_DRAW);
  free(indices);
 }
 vertex_attrib(0, 2, GL_FLOAT, offsetof(struct gl_vertex, pos));
 vertex_attrib(1, 2, GL_FLOAT, offsetof(struct gl_vertex, uv));
 vertex_attrib(2, 1, GL_FLOAT, offsetof(struct gl_vertex, param));
 vertex_attrib(3, 4, GL_UNSIGNED_BYTE, offsetof(struct gl_vertex, color));

 g_gl.Disable(GL_DITHER);
 g_gl.Disable(GL_DEPTH_TEST);
 g_gl.Disable(GL_CULL_FACE);
 g_gl.Disable(GL_STENCIL_TEST);
 g_gl.Enable(GL_BLEND);
 g->blend_enabled = 1;
 g_gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
 g_gl.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
 g_gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);

 {
  GLenum e = g_gl.GetError();
  if (e != GL_NO_ERROR) {
   g_err = e;
   goto fail;
  }
 }
 g->initialized = 1;
 g_step = "ok";
 return 1;

fail_egl_err:
 g_err = (unsigned)g_egl.GetError();
fail:
 g->failed = 1;
 return 0;
}

/* ---- Frame Recording and Submission ---- */

static int submit(struct fmtv_gl *g) {
 if (g->failed) return -2;
 if (g->dirty_x1 > g->dirty_x0 && g->dirty_y1 > g->dirty_y0) {
  g_gl.ActiveTexture(GL_TEXTURE0);
  g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)ATLAS_W);
  uint64_t up0 = tm_now();
  g_gl.TexSubImage2D(GL_TEXTURE_2D, 0, (GLint)g->dirty_x0, (GLint)g->dirty_y0,
                     (GLsizei)(g->dirty_x1 - g->dirty_x0), (GLsizei)(g->dirty_y1 - g->dirty_y0), GL_RED,
                     GL_UNSIGNED_BYTE, g->glyph_shadow + (size_t)g->dirty_y0 * ATLAS_W + g->dirty_x0);
  g->tm.upload_ns += tm_now() - up0;
  g_gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  g_gl.ActiveTexture(GL_TEXTURE1);
  g->dirty_x0 = g->dirty_y0 = ATLAS_W;
  g->dirty_x1 = g->dirty_y1 = 0;
 }
 uint64_t t0 = tm_now();
 if (g->quads) {
  g_gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)g->quads * 4u * sizeof *g->verts), g->verts, GL_STREAM_DRAW);
  for (unsigned s = 0; s < g->segment_count; s++) {
   const struct gl_segment *seg = &g->segments[s];
   if (!seg->count) continue;
   if ((int)seg->prog != g->bound_prog) {
    g_gl.UseProgram(g->progs[seg->prog]);
    g->bound_prog = (int)seg->prog;
   }
   if ((int)seg->blend != g->blend_enabled) {
    if (seg->blend) g_gl.Enable(GL_BLEND);
    else g_gl.Disable(GL_BLEND);
    g->blend_enabled = (int)seg->blend;
   }
   if (seg->image_tex && seg->image_tex != g->bound_image_tex) {
    g_gl.BindTexture(GL_TEXTURE_2D, seg->image_tex);
    g->bound_image_tex = seg->image_tex;
   }
   g_gl.DrawElements(GL_TRIANGLES, (GLsizei)(seg->count * 6u), GL_UNSIGNED_SHORT,
                     (const void *)(uintptr_t)((size_t)seg->first * 6u * sizeof(uint16_t)));
   g->frame_draw_calls++;
  }
 }
 g->quads = 0;
 g->segment_count = 0;
 g->tm.submit_ns += tm_now() - t0;
 GLenum e = g_gl.GetError();
 return e == GL_NO_ERROR ? 0 : fail_gl(g, "frame-draw", e);
}

static struct gl_vertex *next_quad(struct fmtv_gl *g, enum gl_prog_id prog, int blend, GLuint image_tex) {
 uint8_t p = (uint8_t)prog;
 uint8_t b = (uint8_t)(blend ? 1 : 0);
 struct gl_segment *seg = g->segment_count ? &g->segments[g->segment_count - 1u] : NULL;
 int need_new = !seg || seg->prog != p || seg->blend != b ||
                (image_tex && seg->image_tex && seg->image_tex != image_tex);
 if (g->quads >= MAX_FRAME_QUADS || (need_new && g->segment_count >= MAX_SEGMENTS)) {
  if (submit(g) < 0) return NULL;
  seg = NULL;
  need_new = 1;
 }
 if (need_new) {
  seg = &g->segments[g->segment_count++];
  seg->first = g->quads;
  seg->count = 0;
  seg->image_tex = image_tex;
  seg->prog = p;
  seg->blend = b;
 } else if (image_tex) {
  seg->image_tex = image_tex;
 }
 seg->count++;
 return g->verts + (size_t)g->quads++ * 4u;
}

static void put_premul(uint8_t out[4], uint32_t argb) {
 unsigned a = argb >> 24;
 unsigned r = (argb >> 16) & 255u;
 unsigned g = (argb >> 8) & 255u;
 unsigned b = argb & 255u;
 out[0] = (uint8_t)((r * a + 127u) / 255u);
 out[1] = (uint8_t)((g * a + 127u) / 255u);
 out[2] = (uint8_t)((b * a + 127u) / 255u);
 out[3] = (uint8_t)a;
}

static uint32_t lerp_argb(uint32_t top, uint32_t bot, float t) {
 if (top == bot || t <= 0.0f) return top;
 if (t >= 1.0f) return bot;
 uint32_t out = 0;
 for (int shift = 0; shift < 32; shift += 8) {
  float a = (float)((top >> shift) & 255u);
  float b = (float)((bot >> shift) & 255u);
  unsigned v = (unsigned)(a + (b - a) * t + 0.5f);
  if (v > 255u) v = 255u;
  out |= v << shift;
 }
 return out;
}

static void emit_solid_quad(struct gl_vertex *v, float x0, float y0, float x1, float y1,
                            const uint8_t ctop[4], const uint8_t cbot[4]) {
 const float px[4] = {x0, x1, x1, x0};
 const float py[4] = {y0, y0, y1, y1};
 for (int q = 0; q < 4; q++) {
  v[q].pos[0] = px[q];
  v[q].pos[1] = py[q];
  v[q].uv[0] = 0.0f;
  v[q].uv[1] = 0.0f;
  v[q].param = 0.0f;
  memcpy(v[q].color, q < 2 ? ctop : cbot, 4);
 }
}

static void emit_corner_quad(struct gl_vertex *v, float x0, float y0, float x1, float y1,
                             float lx0, float ly0, float lx1, float ly1, float r,
                             const uint8_t ctop[4], const uint8_t cbot[4]) {
 const float px[4] = {x0, x1, x1, x0};
 const float py[4] = {y0, y0, y1, y1};
 const float ux[4] = {lx0, lx1, lx1, lx0};
 const float uy[4] = {ly0, ly0, ly1, ly1};
 for (int q = 0; q < 4; q++) {
  v[q].pos[0] = px[q];
  v[q].pos[1] = py[q];
  v[q].uv[0] = ux[q];
  v[q].uv[1] = uy[q];
  v[q].param = r;
  memcpy(v[q].color, q < 2 ? ctop : cbot, 4);
 }
}

static void emit_tex_quad(struct gl_vertex *v, float x0, float y0, float x1, float y1,
                          float u0, float v0, float u1, float v1, const uint8_t color[4]) {
 const float px[4] = {x0, x1, x1, x0};
 const float py[4] = {y0, y0, y1, y1};
 const float pu[4] = {u0, u1, u1, u0};
 const float pv[4] = {v0, v0, v1, v1};
 for (int q = 0; q < 4; q++) {
  v[q].pos[0] = px[q];
  v[q].pos[1] = py[q];
  v[q].uv[0] = pu[q];
  v[q].uv[1] = pv[q];
  v[q].param = 0.0f;
  memcpy(v[q].color, color, 4);
 }
}

/* ---- Cache Eviction ---- */

static void evict_tex(struct fmtv_gl *g, struct gl_tex_entry *e, int delete_gl) {
 /* A recorded quad may still sample this texture: draw what is recorded first. */
 if (delete_gl && e->tex && g->quads) (void)submit(g);
 GL_LRU_UNLINK(g->tex_head, g->tex_tail, e);
 size_t b = (size_t)(e->hash & (TEX_BUCKETS - 1u));
 struct gl_tex_entry **pp = &g->tex_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 g->tex_bytes -= e->bytes;
 g->tex_entries--;
 if (delete_gl && e->tex) {
  if (g->bound_image_tex == e->tex) g->bound_image_tex = 0;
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

/* ---- Public Backend Entry Points ---- */

struct fmtv_gl *fmtv_gl_create(void *cb_ctx, unsigned axes_mask,
                               fmtv_gl_load_fra1_fn load_fra1,
                               fmtv_gl_render_glyph_fn render_glyph) {
 struct fmtv_gl *g = calloc(1, sizeof *g);
 if (!g) return NULL;
 g->cb_ctx = cb_ctx;
 g->axes_mask = axes_mask;
 g->load_fra1 = load_fra1;
 g->render_glyph = render_glyph;
 g->dpy = EGL_NO_DISPLAY;
 g->ctx = EGL_NO_CONTEXT;
 g->win = EGL_NO_SURFACE;
 g->bound_prog = -1;
 g->blend_enabled = -1;
 g->tm.interval = g->tm.min_swap = g->tm.max_swap = -1;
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
  if (g->ctx != EGL_NO_CONTEXT) {
   /* The window surface goes first: the caller releases the native surface after this. */
   (void)release_window(g);
   if (ensure_current(g)) {
    g->quads = 0; /* nothing more is drawn */
    while (g->tex_tail) evict_tex(g, g->tex_tail, 1);
    if (g->glyph_tex) g_gl.DeleteTextures(1, &g->glyph_tex);
    if (g->image_atlas_tex) g_gl.DeleteTextures(1, &g->image_atlas_tex);
    if (g->vao) g_gl.DeleteVertexArrays(1, &g->vao);
    if (g->vbo) g_gl.DeleteBuffers(1, &g->vbo);
    if (g->ibo) g_gl.DeleteBuffers(1, &g->ibo);
    for (int i = 0; i < PROG_COUNT; i++) {
     if (g->progs[i]) g_gl.DeleteProgram(g->progs[i]);
    }
    g_egl.MakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
   }
   g_egl.DestroyContext(g->dpy, g->ctx);
   g->ctx = EGL_NO_CONTEXT;
  }
  release_egl_display();
  g->dpy = EGL_NO_DISPLAY;
 }
 while (g->tex_tail) evict_tex(g, g->tex_tail, 0);
 clear_all_glyphs(g);
 free(g->verts);
 free(g->glyph_shadow);
 free(g->pad_buf);
 free(g);
}

void fmtv_gl_evict_all_photos(struct fmtv_gl *g) {
 if (!g || !g->tex_head) return;
 int has_ctx = g->initialized && !g->failed && ensure_current(g);
 struct gl_tex_entry *e = g->tex_head;
 while (e) {
  struct gl_tex_entry *next = e->next;
  if (e->is_photo) evict_tex(g, e, has_ctx);
  e = next;
 }
}

void fmtv_gl_evict_photo(struct fmtv_gl *g, const char *name) {
 if (!g || !name || !g->tex_head) return;
 int has_ctx = g->initialized && !g->failed && ensure_current(g);
 struct gl_tex_entry *e = g->tex_head;
 while (e) {
  struct gl_tex_entry *next = e->next;
  if (e->is_photo && strcmp(e->name, name) == 0) evict_tex(g, e, has_ctx);
  e = next;
 }
}

int fmtv_gl_begin_frame(struct fmtv_gl *g) {
 if (!g || g->failed) return -2;
 if (g->win == EGL_NO_SURFACE) {
  g_step = "no-window";
  g_err = 0;
  g->failed = 1;
  return -2;
 }
 if (!ensure_current(g)) {
  g->failed = 1;
  return fail_egl("egl-current");
 }
 for (int drain = 0; g_gl.GetError() != GL_NO_ERROR; drain++) {
  if (drain >= 16) return fail_gl(g, "frame-begin", 0);
 }
 g->quads = 0;
 g->segment_count = 0;
 g->frame_draw_calls = 0;
 g->in_frame = 1;
 /* Back buffer is undefined after a swap: clearing tells a tile-based GPU not to load it. */
 g_gl.Clear(GL_COLOR_BUFFER_BIT);
 return 0;
}

int fmtv_gl_draw_rect(struct fmtv_gl *g, int x, int y, int w, int h,
                      uint32_t top, int radius, uint32_t bottom) {
 if (w <= 0 || h <= 0) return 0;
 if ((top >> 24) == 0 && (bottom >> 24) == 0) return 0;
 if (radius > w / 2) radius = w / 2;
 if (radius > h / 2) radius = h / 2;
 if (radius < 0) radius = 0;
 int opaque = ((top >> 24) == 255u && (bottom >> 24) == 255u);
 int blend = opaque ? 0 : 1;

 if (radius == 0) {
  struct gl_vertex *v = next_quad(g, PROG_SOLID, blend, 0);
  if (!v) return -2;
  uint8_t c0[4], c1[4];
  put_premul(c0, top);
  put_premul(c1, bottom);
  emit_solid_quad(v, (float)x, (float)y, (float)(x + w), (float)(y + h), c0, c1);
  return 0;
 }

 /* 9-slice decomposition: up to 3 flat interior strips on PROG_SOLID (blend=0 if opaque), plus
  * only the 4 tiny r x r corners on PROG_CORNER (smooth anti-aliased SDF, zero discard). */
 float fh = (float)h;
 float fr = (float)radius;
 uint32_t c_y1 = lerp_argb(top, bottom, fr / fh);
 uint32_t c_y2 = lerp_argb(top, bottom, (fh - fr) / fh);
 uint8_t p0[4], p1[4], p2[4], p3[4];
 put_premul(p0, top);
 put_premul(p1, c_y1);
 put_premul(p2, c_y2);
 put_premul(p3, bottom);

 int x0 = x, x1 = x + radius, x2 = x + w - radius, x3 = x + w;
 int y0 = y, y1 = y + radius, y2 = y + h - radius, y3 = y + h;

 /* Middle band (full width, height h - 2r). */
 if (y2 > y1) {
  struct gl_vertex *v = next_quad(g, PROG_SOLID, blend, 0);
  if (!v) return -2;
  emit_solid_quad(v, (float)x0, (float)y1, (float)x3, (float)y2, p1, p2);
 }
 /* Top and bottom center strips (width w - 2r, height r). */
 if (x2 > x1) {
  struct gl_vertex *vt = next_quad(g, PROG_SOLID, blend, 0);
  if (!vt) return -2;
  emit_solid_quad(vt, (float)x1, (float)y0, (float)x2, (float)y1, p0, p1);
  struct gl_vertex *vb = next_quad(g, PROG_SOLID, blend, 0);
  if (!vb) return -2;
  emit_solid_quad(vb, (float)x1, (float)y2, (float)x2, (float)y3, p2, p3);
 }
 /* 4 corner squares (r x r each), batched in one PROG_CORNER segment. */
 {
  struct gl_vertex *v;
  /* Top-left: outer=(x0,y0) -> (r,r), inner=(x1,y1) -> (0,0) */
  v = next_quad(g, PROG_CORNER, 1, 0);
  if (!v) return -2;
  emit_corner_quad(v, (float)x0, (float)y0, (float)x1, (float)y1, fr, fr, 0.0f, 0.0f, fr, p0, p1);
  /* Top-right: outer=(x3,y0) -> (r,r), inner=(x2,y1) -> (0,0) */
  v = next_quad(g, PROG_CORNER, 1, 0);
  if (!v) return -2;
  emit_corner_quad(v, (float)x2, (float)y0, (float)x3, (float)y1, 0.0f, fr, fr, 0.0f, fr, p0, p1);
  /* Bottom-right: outer=(x3,y3) -> (r,r), inner=(x2,y2) -> (0,0) */
  v = next_quad(g, PROG_CORNER, 1, 0);
  if (!v) return -2;
  emit_corner_quad(v, (float)x2, (float)y2, (float)x3, (float)y3, 0.0f, 0.0f, fr, fr, fr, p2, p3);
  /* Bottom-left: outer=(x0,y3) -> (r,r), inner=(x1,y2) -> (0,0) */
  v = next_quad(g, PROG_CORNER, 1, 0);
  if (!v) return -2;
  emit_corner_quad(v, (float)x0, (float)y2, (float)x1, (float)y3, fr, 0.0f, 0.0f, fr, fr, p2, p3);
 }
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
 const uint8_t *alpha = NULL;
 int pitch = 0;
 uint64_t decode_t0 = tm_now();
 int glyph_rc = g->render_glyph(g->cb_ctx, font, size, weight, glyph_id, &left, &top, &gw, &gh, &alpha, &pitch);
 uint64_t decode_dt = tm_now() - decode_t0;
 g->tm.decode_ns += decode_dt;
 COUNT(prep_ns, decode_dt);
 if (glyph_rc < 0) return -1;

 uint16_t ax = 0, ay = 0;
 if (gw > 0 && gh > 0) {
  if ((unsigned)gw > ATLAS_W - 2u || (unsigned)gh > ATLAS_H - 2u || !alpha) return -1;
  if (g->shelf_x + gw + 1u > ATLAS_W) {
   g->shelf_y += g->shelf_h + 1u;
   g->shelf_x = 1u;
   g->shelf_h = 0u;
  }
  if (g->shelf_y + gh + 1u > ATLAS_H) {
   /* Full: draw what already uses the atlas, then start it again. */
   if (submit(g) < 0) return -2;
   clear_all_glyphs(g);
   g->shelf_x = 1u;
   g->shelf_y = 1u;
   g->shelf_h = 0u;
   g->atlas_gen++;
  }
  ax = (uint16_t)g->shelf_x;
  ay = (uint16_t)g->shelf_y;
  g->shelf_x += gw + 1u;
  if (gh > g->shelf_h) g->shelf_h = gh;
  uint64_t copy_t0 = tm_now();
  for (unsigned row = 0; row < gh; row++)
   memcpy(g->glyph_shadow + (size_t)(ay + row) * ATLAS_W + ax, alpha + (ptrdiff_t)row * pitch, gw);
  uint64_t copy_dt = tm_now() - copy_t0;
  g->tm.decode_ns += copy_dt;
  COUNT(prep_ns, copy_dt);
  if (ax < g->dirty_x0) g->dirty_x0 = ax;
  if (ay < g->dirty_y0) g->dirty_y0 = ay;
  if ((unsigned)ax + gw > g->dirty_x1) g->dirty_x1 = (unsigned)ax + gw;
  if ((unsigned)ay + gh > g->dirty_y1) g->dirty_y1 = (unsigned)ay + gh;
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
                      int aligned, int right_align) {
 if (aligned) {
  if (extent < 0) return -1;
  unsigned shift = extent < w ? ((unsigned)w - (unsigned)extent) / (right_align ? 1u : 2u) : 0u;
  x += (int)shift;
  w -= (int)shift;
 }
 int cx0 = x > 0 ? x : 0;
 int cx1 = x + w < WIDTH ? x + w : WIDTH;
 int cy0 = y > 0 ? y : 0;
 int cy1 = y + h < HEIGHT ? y + h : HEIGHT;
 if (cx0 >= cx1 || cy0 >= cy1) return 0;

 uint8_t premul[4];
 put_premul(premul, color);

 for (uint32_t idx = 0; idx < count; idx++) {
  const struct fmtv_gl_shaped_glyph *sg = &glyphs[idx];
  const struct gl_glyph_entry *ge = NULL;
  int grc = get_or_upload_glyph(g, sg->font, size, weight, sg->glyph_id, &ge);
  if (grc < 0) return grc;
  if (!ge->width || !ge->rows || (color >> 24) == 0) continue;

  int gx = x + sg->rel_pen + ge->left + sg->x_off;
  int gy = y + sg->rel_baseline - ge->top - sg->y_off;
  int rx0 = gx > cx0 ? gx : cx0;
  int rx1 = gx + (int)ge->width < cx1 ? gx + (int)ge->width : cx1;
  int ry0 = gy > cy0 ? gy : cy0;
  int ry1 = gy + (int)ge->rows < cy1 ? gy + (int)ge->rows : cy1;
  if (rx0 >= rx1 || ry0 >= ry1) continue;

  struct gl_vertex *v = next_quad(g, PROG_GLYPH, 1, 0);
  if (!v) return -2;
  emit_tex_quad(v, (float)rx0, (float)ry0, (float)rx1, (float)ry1,
                (float)((unsigned)ge->ax + (unsigned)(rx0 - gx)) / (float)ATLAS_W,
                (float)((unsigned)ge->ay + (unsigned)(ry0 - gy)) / (float)ATLAS_H,
                (float)((unsigned)ge->ax + (unsigned)(rx1 - gx)) / (float)ATLAS_W,
                (float)((unsigned)ge->ay + (unsigned)(ry1 - gy)) / (float)ATLAS_H,
                premul);
 }
 return 0;
}

/* Straight to premultiplied alpha in place (BGRA bytes); returns 1 if every pixel is opaque. */
static int premultiply(unsigned char *p, size_t count) {
 int opaque = 1;
 for (size_t i = 0; i < count; i++, p += 4) {
  unsigned a = p[3];
  if (a == 255u) continue;
  opaque = 0;
  for (int c = 0; c < 3; c++) {
   unsigned t = p[c] * a + 127u;
   p[c] = (unsigned char)((t + 1u + (t >> 8)) >> 8);
  }
 }
 return opaque;
}

/* Reserve (sw + 2) x (sh + 2) in the RGBA image atlas so each entry has a 1px duplicated clamp
 * border, avoiding per-fragment clamp() in the shader. Returns 1 placed (inner origin in *ax,*ay),
 * 0 for standalone texture, -2 on GPU failure. */
static int image_atlas_place(struct fmtv_gl *g, uint32_t sw, uint32_t sh, uint16_t *ax, uint16_t *ay) {
 if (sw > IMAGE_ATLAS_MAX || sh > IMAGE_ATLAS_MAX) return 0;
 uint32_t pw = sw + 2u, ph = sh + 2u;
 if (!g->image_atlas_tex) {
  g_gl.GenTextures(1, &g->image_atlas_tex);
  if (!g->image_atlas_tex) return 0;
  g_gl.BindTexture(GL_TEXTURE_2D, g->image_atlas_tex);
  g->bound_image_tex = g->image_atlas_tex;
  texture_params(GL_LINEAR);
  g_gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)IMAGE_ATLAS_W, (GLsizei)IMAGE_ATLAS_H);
 }
 if (g->ishelf_x + pw > IMAGE_ATLAS_W) {
  g->ishelf_y += g->ishelf_h;
  g->ishelf_x = 0;
  g->ishelf_h = 0;
 }
 if (g->ishelf_y + ph > IMAGE_ATLAS_H) {
  if (g->image_atlas_reset_frame && g->frames_gpu + 1u - g->image_atlas_reset_frame <= 1u) return 0;
  if (submit(g) < 0) return -2;
  struct gl_tex_entry *e = g->tex_head;
  while (e) {
   struct gl_tex_entry *next = e->next;
   if (!e->tex) evict_tex(g, e, 0);
   e = next;
  }
  g->ishelf_x = g->ishelf_y = g->ishelf_h = 0;
  g->image_atlas_gen++;
  g->image_atlas_reset_frame = g->frames_gpu + 1u;
 }
 *ax = (uint16_t)(g->ishelf_x + 1u);
 *ay = (uint16_t)(g->ishelf_y + 1u);
 g->ishelf_x += pw;
 if (ph > g->ishelf_h) g->ishelf_h = ph;
 return 1;
}

static unsigned char *build_padded_rgba(struct fmtv_gl *g, const unsigned char *src, uint32_t sw, uint32_t sh) {
 size_t pw = (size_t)sw + 2u, ph = (size_t)sh + 2u;
 size_t need = pw * ph * 4u;
 if (need > g->pad_cap) {
  unsigned char *nb = realloc(g->pad_buf, need);
  if (!nb) return NULL;
  g->pad_buf = nb;
  g->pad_cap = need;
 }
 unsigned char *dst = g->pad_buf;
 size_t sstride = (size_t)sw * 4u;
 size_t dstride = pw * 4u;
 for (uint32_t y = 0; y < sh; y++) {
  const unsigned char *sr = src + (size_t)y * sstride;
  unsigned char *dr = dst + (size_t)(y + 1u) * dstride;
  memcpy(dr, sr, 4u);
  memcpy(dr + 4u, sr, sstride);
  memcpy(dr + 4u + sstride, sr + sstride - 4u, 4u);
 }
 memcpy(dst, dst + dstride, dstride);
 memcpy(dst + (size_t)(sh + 1u) * dstride, dst + (size_t)sh * dstride, dstride);
 return dst;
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
   if (g->failed) return -2;
   break;
  }
 }

 uint32_t sw = 0, sh = 0;
 void *buffer = NULL;
 unsigned char *pixels = NULL;
 int opaque = 0;
 uint64_t decode_t0 = tm_now();
 int lrc = g->load_fra1(g->cb_ctx, name, is_photo, psig, &sw, &sh, &buffer, &pixels);
 if (lrc > 0) opaque = premultiply(pixels, (size_t)sw * (size_t)sh);
 uint64_t decode_dt = tm_now() - decode_t0;
 g->tm.decode_ns += decode_dt;
 COUNT(prep_ns, decode_dt);
 if (lrc <= 0) {
  free(buffer);
  if (is_photo) fmtv_gl_evict_photo(g, name);
  return lrc;
 }

 size_t pbytes = (size_t)sw * (size_t)sh * 4u;
 if (pbytes > MAX_GL_TEX_BYTES) {
  free(buffer);
  return -1;
 }
 while ((g->tex_entries >= MAX_GL_TEX_ENTRIES || g->tex_bytes + pbytes > MAX_GL_TEX_BYTES) &&
        g->tex_tail) {
  evict_tex(g, g->tex_tail, 1);
 }
 if (g->failed) {
  free(buffer);
  return -2;
 }

 struct gl_tex_entry *e = calloc(1, sizeof *e);
 if (!e) {
  free(buffer);
  return -1;
 }
 int placed = image_atlas_place(g, sw, sh, &e->ax, &e->ay);
 if (placed < 0) {
  free(buffer);
  free(e);
  return -2;
 }
 unsigned char *padded = NULL;
 if (placed) {
  uint64_t pad_t0 = tm_now();
  padded = build_padded_rgba(g, pixels, sw, sh);
  uint64_t pad_dt = tm_now() - pad_t0;
  g->tm.decode_ns += pad_dt;
  COUNT(prep_ns, pad_dt);
  if (!padded) {
   free(buffer);
   free(e);
   return -1;
  }
 }
 uint64_t upload_t0 = tm_now();
 if (placed) {
  if (g->bound_image_tex != g->image_atlas_tex) {
   g_gl.BindTexture(GL_TEXTURE_2D, g->image_atlas_tex);
   g->bound_image_tex = g->image_atlas_tex;
  }
  g_gl.TexSubImage2D(GL_TEXTURE_2D, 0, (GLint)(e->ax - 1u), (GLint)(e->ay - 1u),
                     (GLsizei)(sw + 2u), (GLsizei)(sh + 2u), GL_RGBA, GL_UNSIGNED_BYTE, padded);
 } else {
  g_gl.GenTextures(1, &e->tex);
  if (e->tex) {
   g_gl.BindTexture(GL_TEXTURE_2D, e->tex);
   g->bound_image_tex = e->tex;
   texture_params(GL_LINEAR);
   g_gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)sw, (GLsizei)sh);
   g_gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)sw, (GLsizei)sh, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  }
 }
 g->tm.upload_ns += tm_now() - upload_t0;
 free(buffer);
 GLenum err = g_gl.GetError();
 if ((!placed && !e->tex) || err != GL_NO_ERROR) {
  if (e->tex) {
   if (g->bound_image_tex == e->tex) g->bound_image_tex = 0;
   g_gl.DeleteTextures(1, &e->tex);
  }
  free(e);
  return fail_gl(g, "texture-upload", err);
 }
 e->hash = h;
 snprintf(e->name, sizeof e->name, "%s", name);
 e->is_photo = is_photo;
 if (psig) e->psig = *psig;
 e->sw = sw;
 e->sh = sh;
 e->opaque = opaque;
 e->bytes = pbytes;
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

 float tw = te->tex ? (float)sw : (float)IMAGE_ATLAS_W;
 float th = te->tex ? (float)sh : (float)IMAGE_ATLAS_H;
 float ox = te->tex ? 0.0f : (float)te->ax;
 float oy = te->tex ? 0.0f : (float)te->ay;
 GLuint tex = te->tex ? te->tex : g->image_atlas_tex;
 int px0 = x + off_x;
 int py0 = y + off_y;
 float u0 = (ox + (float)cx) / tw;
 float v0 = (oy + (float)cy) / th;
 float u1 = (ox + (float)(cx + cw)) / tw;
 float v1 = (oy + (float)(cy + ch)) / th;

 uint8_t color[4] = {255, 255, 255, 255};
 int is_tint = 0;
 int blend = 1;
 if (animated) {
  color[3] = (uint8_t)tint;
  if (te->opaque && color[3] == 255u) blend = 0;
 } else if (tint) {
  is_tint = 1;
  put_premul(color, tint);
 } else {
  if (te->opaque) blend = 0;
 }

 if (radius > 0u) {
  /* Rare rounded image (photo card): flush pending batch, set uniforms, draw 1 quad. */
  if (g->quads && submit(g) < 0) return -2;
  if (!ensure_rounded_image_prog(g)) return fail_gl(g, "shaders-rounded-image", g_gl.GetError());
  if (g->bound_prog != PROG_IMAGE_ROUNDED) {
   g_gl.UseProgram(g->progs[PROG_IMAGE_ROUNDED]);
   g->bound_prog = PROG_IMAGE_ROUNDED;
  }
  g_gl.Uniform4f(g->u_round_rect, (float)px0, (float)py0, (float)rw, (float)rh);
  g_gl.Uniform1f(g->u_round_radius, (float)radius);
  g_gl.Uniform1i(g->u_round_mode, is_tint ? 1 : 0);
  struct gl_vertex *v = next_quad(g, PROG_IMAGE_ROUNDED, 1, tex);
  if (!v) return -2;
  emit_tex_quad(v, (float)px0, (float)py0, (float)(px0 + rw), (float)(py0 + rh), u0, v0, u1, v1, color);
  return submit(g);
 }

 enum gl_prog_id prog = is_tint ? PROG_IMAGE_TINT : PROG_IMAGE;
 struct gl_vertex *v = next_quad(g, prog, blend, tex);
 if (!v) return -2;
 emit_tex_quad(v, (float)px0, (float)py0, (float)(px0 + rw), (float)(py0 + rh), u0, v0, u1, v1, color);
 return 0;
}

#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
/* Host-only read-back: back buffer to top-down premultiplied ARGB before swap. */
static int host_read_back(uint32_t *out) {
 unsigned char *rgba = malloc((size_t)WIDTH * HEIGHT * 4u);
 if (!rgba) return -1;
 g_gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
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

int fmtv_gl_end_frame(struct fmtv_gl *g) {
 if (!g || g->failed || !g->in_frame) return -2;
 g->in_frame = 0;
 if (submit(g) < 0) return -2;
#ifdef FMTV_RASTER_TEST
 if (g->test_fail == 2) {
  g->test_fail = 0;
  return fail_gl(g, "frame-test", 0);
 }
#endif
#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
 if (g->capture && host_read_back(g->capture) < 0) return fail_gl(g, "host-read-back", 0);
#endif
 uint64_t t0 = tm_now();
 if (g->tm.finish) g_gl.Finish();
 uint64_t t1 = tm_now();
 g->tm.finish_ns += t1 - t0;
 if (g_egl.SwapBuffers(g->dpy, g->win) != EGL_TRUE) {
  g->failed = 1;
  return fail_egl("egl-swap");
 }
 uint64_t swap_dt = tm_now() - t1;
 g->tm.swap_ns += swap_dt;
 if (swap_dt > g->tm.swap_max_ns) g->tm.swap_max_ns = swap_dt;
 g->frames_gpu++;
 if (g->frames_gpu == 1u) g->tm.upload_first_ns = g->tm.upload_ns;
 g->swaps++;
 g->last_draw_calls = g->frame_draw_calls;
 g->tm.draw_calls += g->frame_draw_calls;
 return 0;
}

static int attach_window_untimed(struct fmtv_gl *g, void *native_window) {
 int pbuffer = 0;
#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
 pbuffer = native_window == fmtv_gl_pbuffer_window();
#endif

 const EGLint want[] = {EGL_SURFACE_TYPE, pbuffer ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT,
                        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
 EGLConfig configs[32];
 EGLint count = 0;
 if (g_egl.ChooseConfig(g->dpy, want, configs, 32, &count) != EGL_TRUE) return fail_egl("egl-window-config");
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
#ifdef FMTV_RASTER_TEST
 if (g->test_fail == 1) {
  g->test_fail = 0;
  g_step = "egl-window-surface-test";
  return -2;
 }
#endif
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
 if (g_egl.MakeCurrent(g->dpy, g->win, g->win, g->ctx) != EGL_TRUE) return fail_egl("egl-window-current");
 const GLenum back = GL_BACK;
 g_gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
 g_gl.DrawBuffers(1, &back);
 g_gl.ReadBuffer(GL_BACK);
 g_gl.Viewport(0, 0, WIDTH, HEIGHT);
 struct fmtv_gl_timing *tm = &g->tm;
 (void)g_egl.GetConfigAttrib(g->dpy, pick, EGL_MIN_SWAP_INTERVAL, &tm->min_swap);
 (void)g_egl.GetConfigAttrib(g->dpy, pick, EGL_MAX_SWAP_INTERVAL, &tm->max_swap);
 if (env_swap_interval() >= 0) {
  tm->interval = g_egl.SwapInterval && g_egl.SwapInterval(g->dpy, env_swap_interval()) == EGL_TRUE ? env_swap_interval() : -2;
  (void)g_egl.GetError();
 }
 tm->finish = g_gl.Finish && getenv("ALVIDAA_GPU_FINISH") && getenv("ALVIDAA_GPU_FINISH")[0] == '1';
 GLenum e = g_gl.GetError();
 if (e != GL_NO_ERROR) {
  g_step = "egl-window-state";
  g_err = e;
  return -2;
 }
 g_step = "ok";
 return 0;
}

int fmtv_gl_attach_window(struct fmtv_gl *g, void *native_window) {
 if (!g || g->failed || !native_window) return -2;
 if (g->win != EGL_NO_SURFACE) return 0;
 uint64_t start_t0 = tm_now();
 int rc = 0;
 if (!init_gl_resources(g)) {
  rc = -2;
 } else if (!ensure_current(g)) {
  rc = fail_egl("egl-current");
 } else {
  for (int drain = 0; g_gl.GetError() != GL_NO_ERROR; drain++) {
   if (drain >= 16) {
    g_step = "egl-window-errors";
    rc = -2;
    break;
   }
  }
  if (!rc) rc = attach_window_untimed(g, native_window);
 }
 g->tm.start_ns += tm_now() - start_t0;
 if (rc < 0) g->failed = 1;
 return rc;
}

int fmtv_gl_detach_window(struct fmtv_gl *g) {
 if (!g || g->win == EGL_NO_SURFACE) return 0;
 if (release_window(g)) return 0;
 g->failed = 1;
 return -2;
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

#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
void *fmtv_gl_pbuffer_window(void) {
 static char tag;
 return &tag;
}

void fmtv_gl_set_capture(struct fmtv_gl *g, uint32_t *out) {
 if (g) g->capture = out;
}
#endif

#ifdef FMTV_RASTER_TEST
void fmtv_gl_get_stats(const struct fmtv_gl *g, struct fmtv_gl_stats *out) {
 if (!out) return;
 memset(out, 0, sizeof *out);
 if (!g) return;
 out->active = (g->initialized && !g->failed) ? 1 : 0;
 out->window = g->win != EGL_NO_SURFACE;
 out->frames_gpu = g->frames_gpu;
 out->swaps = g->swaps;
 out->tex_bytes = g->tex_bytes;
 out->tex_entries = g->tex_entries;
 out->glyph_entries = g->glyph_entries;
 out->atlas_gen = g->atlas_gen;
 out->image_atlas_gen = g->image_atlas_gen;
 out->last_draw_calls = g->last_draw_calls;
}

void fmtv_gl_test_fail(struct fmtv_gl *g, int where) {
 if (g) g->test_fail = where;
}
#endif
