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
/* Returns 1 when the context is live; always fills the last init step (the failing one on failure). */
int fmtv_gl_info(const struct fmtv_gl *g, int *major, int *minor, unsigned *platform, const char **step);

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
void fmtv_raster_gl_test_stats(const struct fmtv_raster *r, struct fmtv_gl_stats *out);
void fmtv_raster_gl_test_fail_next(struct fmtv_raster *r);
#endif

#endif
