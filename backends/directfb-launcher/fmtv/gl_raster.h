/* SPDX-License-Identifier: MIT */
#ifndef FMTV_GL_RASTER_H
#define FMTV_GL_RASTER_H

#include <stddef.h>
#include <stdint.h>

struct fmtv_gl;
struct fmtv_raster;

struct fmtv_gl_photo_sig {
 uint64_t images_gen;
 int valid;
 uint64_t dev;
 uint64_t ino;
 int64_t size;
 int64_t mtime_sec;
 long mtime_nsec;
 int64_t ctime_sec;
 long ctime_nsec;
};

struct fmtv_gl_shaped_glyph {
 uint8_t font;
 uint32_t glyph_id;
 int32_t rel_pen;
 int32_t rel_baseline;
 int32_t x_off;
 int32_t y_off;
};

/* Cumulative CLOCK_MONOTONIC nanoseconds. start: init and window attach (context, FBO, shaders).
 * upload: glTexImage2D/glTexSubImage2D calls only; decode: the image and glyph callbacks.
 * finish_ns is the glFinish wait before the pass, non-zero only with ALVIDAA_GPU_FINISH=1.
 * interval: -1 not requested, -2 requested but refused, else the value set. */
struct fmtv_gl_timing {
 uint64_t start_ns, upload_ns, upload_first_ns, decode_ns, finish_ns, pass_ns, swap_ns, swap_max_ns;
 int finish, interval, min_swap, max_swap;
};

struct fmtv_gl_rect {
 int x0, y0, x1, y1;
};

struct fmtv_gl_stats {
 int active;
 unsigned fallbacks;
 unsigned frames_gpu;
 size_t tex_bytes;
 unsigned tex_entries;
 unsigned glyph_entries;
 unsigned atlas_gen;
 unsigned last_draw_calls;
 unsigned last_readback_calls;
 size_t last_readback_bytes;
 int direct;
 unsigned swaps;
};

/* What the attached EGL window surface reported (direct presentation). */
struct fmtv_gl_window_info {
 int config_id, red, green, blue, alpha, surface_type;
 int swap_behavior;  /* EGL_SWAP_BEHAVIOR value */
 int buffer_age_ext; /* EGL_EXT_buffer_age advertised */
 int buffer_age;     /* last age queried before a composite; -1 unsupported, -2 query failed */
};

typedef int (*fmtv_gl_load_fra1_fn)(void *ctx, const char *name, int is_photo,
                                    const struct fmtv_gl_photo_sig *psig,
                                    uint32_t *sw_out, uint32_t *sh_out,
                                    int *opaque_out, uint32_t **pixels_out);

typedef int (*fmtv_gl_render_glyph_fn)(void *ctx, uint8_t font, uint32_t size,
                                       uint32_t weight, uint32_t glyph_id,
                                       int16_t *left_out, int16_t *top_out,
                                       uint16_t *width_out, uint16_t *rows_out,
                                       uint8_t **alpha_out);

struct fmtv_gl *fmtv_gl_create(void *cb_ctx, unsigned axes_mask,
                               fmtv_gl_load_fra1_fn load_fra1,
                               fmtv_gl_render_glyph_fn render_glyph);
void fmtv_gl_destroy(struct fmtv_gl *g);
int fmtv_gl_env_disabled(void);
/* ALVIDAA_GPU=direct: present GPU frames on the caller's window instead of reading them back. */
int fmtv_gl_env_direct(void);
/* Returns 1 when the context is live; always fills the last step entered (the failing one on
 * failure) and the EGL or GL error code recorded with it (0 when none). */
int fmtv_gl_info(const struct fmtv_gl *g, int *major, int *minor, unsigned *platform,
                 const char **step, unsigned *err);

/* Direct presentation. native_window is the vendor EGLNativeWindowType (IDirectFBSurface *).
 * attach creates the EGL window surface and makes it current; detach unbinds and destroys it
 * and must run before the caller releases that surface. present composites the persistent
 * FBO onto the whole back buffer and swaps. -2 means the backend is unusable: destroy it. */
int fmtv_gl_attach_window(struct fmtv_gl *g, void *native_window);
int fmtv_gl_detach_window(struct fmtv_gl *g);
int fmtv_gl_present(struct fmtv_gl *g);
void fmtv_gl_get_timing(const struct fmtv_gl *g, struct fmtv_gl_timing *out);
int fmtv_gl_window_info(const struct fmtv_gl *g, struct fmtv_gl_window_info *out);

void fmtv_gl_evict_all_photos(struct fmtv_gl *g);
void fmtv_gl_evict_photo(struct fmtv_gl *g, const char *name);

int fmtv_gl_begin_frame(struct fmtv_gl *g, int full);
int fmtv_gl_begin_rect(struct fmtv_gl *g, int dx0, int dy0, int dx1, int dy1, int need_clear);
int fmtv_gl_draw_rect(struct fmtv_gl *g, int x, int y, int w, int h,
                      uint32_t top, int radius, uint32_t bottom);
int fmtv_gl_draw_text(struct fmtv_gl *g,
                      const struct fmtv_gl_shaped_glyph *glyphs, uint32_t count, int extent,
                      int x, int y, int w, int h, uint32_t color,
                      unsigned size, unsigned weight,
                      int aligned, int right_align,
                      int dx0, int dy0, int dx1, int dy1);
int fmtv_gl_draw_image(struct fmtv_gl *g, const char *name, int is_photo,
                       const struct fmtv_gl_photo_sig *psig,
                       int x, int y, int w, int h,
                       uint32_t tint, unsigned style, int animated);
int fmtv_gl_end_frame(struct fmtv_gl *g, const struct fmtv_gl_rect *rects,
                      int rect_count, int full, uint32_t *pixels_out);

#ifdef FMTV_RASTER_TEST
void fmtv_gl_get_stats(const struct fmtv_gl *g, struct fmtv_gl_stats *out);
void fmtv_gl_test_arm_fail(struct fmtv_gl *g);
/* A native_window value that attaches a 1920x1080 pbuffer instead of a window surface. */
void *fmtv_gl_test_pbuffer_window(void);
/* where: 1 = fail attach right after the surface exists, 2 = fail present right before the swap. */
void fmtv_gl_test_fail_direct(struct fmtv_gl *g, int where);
/* Reads the attached surface back as top-down premultiplied ARGB (raster pixel layout). */
int fmtv_gl_test_read_window(struct fmtv_gl *g, uint32_t *out);
void fmtv_raster_gl_test_stats(const struct fmtv_raster *r, struct fmtv_gl_stats *out);
void fmtv_raster_gl_test_fail_next(struct fmtv_raster *r);
void fmtv_raster_gl_test_fail_direct(struct fmtv_raster *r, int where);
int fmtv_raster_gl_test_read_window(struct fmtv_raster *r, uint32_t *out);
#endif

#endif
