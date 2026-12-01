/* SPDX-License-Identifier: MIT
 * Native CPU scene renderer. FreeType + HarfBuzz, not HTML or a browser.
 */
#include "raster.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb-ft.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef ALVIDAA_FMTV_GL
#include "gl_raster.h"
#endif

#define WIDTH 1920
#define HEIGHT 1080
#define MAX_FONTS 8
#define MAX_DIRTY_RECTS 16
#define DIFF_LOOKAHEAD 16

#define MAX_RAW_BYTES (16u * 1024u * 1024u)
#define MAX_RAW_ENTRIES 64u
#define RAW_BUCKETS 128u

#define MAX_SCALED_BYTES (8u * 1024u * 1024u)
#define MAX_SCALED_SINGLE (4u * 1024u * 1024u)
#define MAX_SCALED_ENTRIES 128u
#define SCALED_BUCKETS 256u

#define MAX_GLYPH_BYTES (4u * 1024u * 1024u)
#define MAX_GLYPH_ENTRIES 2048u
#define GLYPH_BUCKETS 4096u

#define MAX_SHAPE_BYTES (2u * 1024u * 1024u)
#define MAX_SHAPE_ENTRIES 512u
#define SHAPE_BUCKETS 1024u

struct photo_sig {
 uint64_t images_gen;
 int valid;
 dev_t dev;
 ino_t ino;
 off_t size;
 time_t mtime_sec;
 long mtime_nsec;
 time_t ctime_sec;
 long ctime_nsec;
};

struct raw_entry {
 struct raw_entry *prev, *next, *hnext;
 uint64_t hash;
 char name[90];
 int is_photo;
 struct photo_sig psig;
 uint32_t sw, sh;
 int opaque;
 size_t bytes;
 uint32_t *pixels;
};

struct scaled_entry {
 struct scaled_entry *prev, *next, *hnext;
 uint64_t hash;
 char name[90];
 int is_photo;
 struct photo_sig psig;
 int dst_w, dst_h;
 unsigned style;
 int off_x, off_y, rw, rh;
 size_t bytes;
 uint32_t *argb;
};

struct glyph_entry {
 struct glyph_entry *prev, *next, *hnext;
 uint64_t hash;
 uint8_t font;
 uint32_t size, eff_weight, glyph_id;
 int16_t left, top;
 uint16_t width, rows;
 size_t bytes;
 uint8_t *alpha;
};

struct shaped_glyph {
 uint8_t font;
 uint32_t glyph_id;
 int32_t rel_pen;
 int32_t rel_baseline;
 int32_t x_off;
 int32_t y_off;
};

struct shape_entry {
 struct shape_entry *prev, *next, *hnext;
 uint64_t hash;
 uint32_t size, weight;
 char lang[33];
 uint16_t len;
 unsigned char bytes[256];
 int extent;
 unsigned missing;
 uint32_t count;
 size_t byte_size;
 struct shaped_glyph *glyphs;
};

struct scene_cmd {
 uint32_t op, x, y, w, h, c, style, n;
 size_t offset;
 uint64_t hash;
 char lang[33];
 int is_photo;
 struct photo_sig psig;
 unsigned missing;
 int32_t matched_prev;
 int temp_extent;
 uint32_t temp_count;
 struct shaped_glyph *temp_glyphs;
};

struct rect {
 int x0, y0, x1, y1;
};

struct dirty_list {
 int count;
 int full;
 struct rect rects[MAX_DIRTY_RECTS];
};

struct fmtv_raster {
 int dir, images;
 uint64_t images_gen;
 FT_Library library;
 FT_Face fonts[MAX_FONTS];
 FT_MM_Var *axes[MAX_FONTS];
 hb_font_t *hb_fonts[MAX_FONTS];
 hb_buffer_t *hb_buf;
 unsigned sizes[MAX_FONTS], weights[MAX_FONTS], pixel_sizes[MAX_FONTS];
 unsigned char *font_bytes[MAX_FONTS];
 unsigned count, missing, revision;
 char language[33];

 struct raw_entry *raw_head, *raw_tail, *raw_buckets[RAW_BUCKETS];
 size_t raw_bytes;
 unsigned raw_entries;

 struct scaled_entry *scaled_head, *scaled_tail, *scaled_buckets[SCALED_BUCKETS];
 size_t scaled_bytes;
 unsigned scaled_entries;

 struct glyph_entry *glyph_head, *glyph_tail, *glyph_buckets[GLYPH_BUCKETS];
 size_t glyph_bytes;
 unsigned glyph_entries;

 struct shape_entry *shape_head, *shape_tail, *shape_buckets[SHAPE_BUCKETS];
 size_t shape_bytes;
 unsigned shape_entries;

 int has_prev;
 struct scene_cmd *prev_cmds, *curr_cmds;
 size_t prev_n, prev_cap, curr_cap;
 unsigned char *prev_bytes, *curr_bytes;
 size_t prev_bytes_len, prev_bytes_cap, curr_bytes_cap;

 unsigned last_dirty_count;
 uint64_t last_dirty_area;

 int gpu_state; /* 0 undecided, 1 active, 2 inactive: renderer line already printed */
 int drew, drew_gpu; /* set by the draw that repainted pixels; read by fmtv_raster_draw */
 unsigned frames, gpu_frames;
 uint64_t first_ns, sum_ns, max_ns;
 unsigned cpu_present_frames; /* presenter-reported lock+copy+flip, see fmtv_raster_note_present */
 uint64_t cpu_present_sum_ns, cpu_present_max_ns;

#ifdef ALVIDAA_FMTV_GL
 struct fmtv_gl *gl;
 int gl_disabled;
 unsigned gl_fallbacks;
 void *window;  /* direct presentation target; while set, GPU frames skip pixels */
 int on_window; /* the window shows the latest drawn frame */
 unsigned direct_frames;
 int buffer_age; /* as reported before the last composite */
 uint64_t present_sum_ns, present_max_ns, scene_sum_ns;
#ifdef FMTV_RASTER_TEST
 int gl_fail_next;
#endif
#endif

 uint32_t pixels[WIDTH * HEIGHT];
};

#ifdef FMTV_RASTER_TEST
struct fmtv_raster_stats {
 size_t raw_bytes;
 unsigned raw_entries;
 size_t scaled_bytes;
 unsigned scaled_entries;
 size_t glyph_bytes;
 unsigned glyph_entries;
 size_t shape_bytes;
 unsigned shape_entries;
 unsigned last_dirty_count;
 uint64_t last_dirty_area;
};

void fmtv_raster_test_stats(const struct fmtv_raster *r, struct fmtv_raster_stats *out) {
 if (!r || !out) return;
 out->raw_bytes = r->raw_bytes;
 out->raw_entries = r->raw_entries;
 out->scaled_bytes = r->scaled_bytes;
 out->scaled_entries = r->scaled_entries;
 out->glyph_bytes = r->glyph_bytes;
 out->glyph_entries = r->glyph_entries;
 out->shape_bytes = r->shape_bytes;
 out->shape_entries = r->shape_entries;
 out->last_dirty_count = r->last_dirty_count;
 out->last_dirty_area = r->last_dirty_area;
}

#ifdef ALVIDAA_FMTV_GL
void fmtv_raster_gl_test_stats(const struct fmtv_raster *r, struct fmtv_gl_stats *out) {
 if (!out) return;
 memset(out, 0, sizeof *out);
 if (!r) return;
 if (r->gl) fmtv_gl_get_stats(r->gl, out);
 out->fallbacks = r->gl_fallbacks;
}

void fmtv_raster_gl_test_fail_next(struct fmtv_raster *r) {
 if (!r) return;
 r->gl_fail_next = 1;
 if (r->gl) fmtv_gl_test_arm_fail(r->gl);
}

void fmtv_raster_gl_test_fail_direct(struct fmtv_raster *r, int where) {
 if (r && r->gl) fmtv_gl_test_fail_direct(r->gl, where);
}

int fmtv_raster_gl_test_read_window(struct fmtv_raster *r, uint32_t *out) {
 return r && r->gl ? fmtv_gl_test_read_window(r->gl, out) : -1;
}
#endif
#endif

static uint32_t word(const unsigned char *p) {
 return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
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

static uint64_t fnv1a_psig(uint64_t h, const struct photo_sig *s) {
 h = fnv1a_add(h, &s->images_gen, sizeof s->images_gen);
 h = fnv1a_add(h, &s->valid, sizeof s->valid);
 if (s->valid) {
  h = fnv1a_add(h, &s->dev, sizeof s->dev);
  h = fnv1a_add(h, &s->ino, sizeof s->ino);
  h = fnv1a_add(h, &s->size, sizeof s->size);
  h = fnv1a_add(h, &s->mtime_sec, sizeof s->mtime_sec);
  h = fnv1a_add(h, &s->mtime_nsec, sizeof s->mtime_nsec);
  h = fnv1a_add(h, &s->ctime_sec, sizeof s->ctime_sec);
  h = fnv1a_add(h, &s->ctime_nsec, sizeof s->ctime_nsec);
 }
 return h;
}

static int psig_equal(const struct photo_sig *a, const struct photo_sig *b) {
 if (a->images_gen != b->images_gen || a->valid != b->valid) return 0;
 if (!a->valid) return 1;
 return a->dev == b->dev && a->ino == b->ino && a->size == b->size &&
        a->mtime_sec == b->mtime_sec && a->mtime_nsec == b->mtime_nsec &&
        a->ctime_sec == b->ctime_sec && a->ctime_nsec == b->ctime_nsec;
}

static void stat_photo(int images_fd, uint64_t gen, const char *name, struct photo_sig *sig) {
 memset(sig, 0, sizeof *sig);
 sig->images_gen = gen;
 if (images_fd < 0) return;
 struct stat st;
 if (fstatat(images_fd, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return;
 if (!S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > 12 + (size_t)WIDTH * HEIGHT * 4) return;
 sig->valid = 1;
 sig->dev = st.st_dev;
 sig->ino = st.st_ino;
 sig->size = st.st_size;
 sig->mtime_sec = st.st_mtim.tv_sec;
 sig->mtime_nsec = st.st_mtim.tv_nsec;
 sig->ctime_sec = st.st_ctim.tv_sec;
 sig->ctime_nsec = st.st_ctim.tv_nsec;
}

static unsigned char *load(int dir, const char *name, size_t maximum, size_t *length) {
 int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
 if (fd < 0) return NULL;
 struct stat st;
 unsigned char *p = NULL;
 *length = 0;
 if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || (uint64_t)st.st_size > maximum) goto done;
 p = malloc((size_t)st.st_size + 1);
 if (!p) goto done;
 while (*length < (size_t)st.st_size + 1) {
  ssize_t n = read(fd, p + *length, (size_t)st.st_size + 1 - *length);
  if (n < 0 && errno == EINTR) continue;
  if (n < 0) { free(p); p = NULL; goto done; }
  if (!n) break;
  *length += (size_t)n;
 }
 if (*length != (size_t)st.st_size) { free(p); p = NULL; goto done; }
 p[*length] = 0;
done:
 close(fd);
 return p;
}

static int asset_key(const unsigned char *s, size_t n) {
 if (!n || n > 80) return 0;
 for (size_t i = 0; i < n; i++) {
  if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
        (s[i] >= '0' && s[i] <= '9') || s[i] == '-' || s[i] == '_')) return 0;
 }
 return 1;
}

/* ---- Cache LRU & Hash Helpers ---- */

#define LRU_TOUCH(head, tail, e) do { \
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

#define LRU_PUSH_HEAD(head, tail, e) do { \
 (e)->prev = NULL; \
 (e)->next = (head); \
 if (head) (head)->prev = (e); \
 (head) = (e); \
 if (!(tail)) (tail) = (e); \
} while (0)

#define LRU_UNLINK(head, tail, e) do { \
 if ((e)->prev) (e)->prev->next = (e)->next; else (head) = (e)->next; \
 if ((e)->next) (e)->next->prev = (e)->prev; else (tail) = (e)->prev; \
} while (0)

static void raw_evict(struct fmtv_raster *r, struct raw_entry *e) {
 LRU_UNLINK(r->raw_head, r->raw_tail, e);
 size_t b = (size_t)(e->hash & (RAW_BUCKETS - 1u));
 struct raw_entry **pp = &r->raw_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 r->raw_bytes -= e->bytes;
 r->raw_entries--;
 free(e->pixels);
 free(e);
}

static void scaled_evict(struct fmtv_raster *r, struct scaled_entry *e) {
 LRU_UNLINK(r->scaled_head, r->scaled_tail, e);
 size_t b = (size_t)(e->hash & (SCALED_BUCKETS - 1u));
 struct scaled_entry **pp = &r->scaled_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 r->scaled_bytes -= e->bytes;
 r->scaled_entries--;
 free(e->argb);
 free(e);
}

static void glyph_evict(struct fmtv_raster *r, struct glyph_entry *e) {
 LRU_UNLINK(r->glyph_head, r->glyph_tail, e);
 size_t b = (size_t)(e->hash & (GLYPH_BUCKETS - 1u));
 struct glyph_entry **pp = &r->glyph_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 r->glyph_bytes -= e->bytes;
 r->glyph_entries--;
 free(e->alpha);
 free(e);
}

static void shape_evict(struct fmtv_raster *r, struct shape_entry *e) {
 LRU_UNLINK(r->shape_head, r->shape_tail, e);
 size_t b = (size_t)(e->hash & (SHAPE_BUCKETS - 1u));
 struct shape_entry **pp = &r->shape_buckets[b];
 while (*pp && *pp != e) pp = &(*pp)->hnext;
 if (*pp) *pp = e->hnext;
 r->shape_bytes -= e->byte_size;
 r->shape_entries--;
 free(e->glyphs);
 free(e);
}

static void evict_all_photos(struct fmtv_raster *r) {
 struct raw_entry *re = r->raw_head;
 while (re) {
  struct raw_entry *next = re->next;
  if (re->is_photo) raw_evict(r, re);
  re = next;
 }
 struct scaled_entry *se = r->scaled_head;
 while (se) {
  struct scaled_entry *next = se->next;
  if (se->is_photo) scaled_evict(r, se);
  se = next;
 }
}

static void evict_photo_by_name(struct fmtv_raster *r, const char *name) {
 struct raw_entry *re = r->raw_head;
 while (re) {
  struct raw_entry *next = re->next;
  if (re->is_photo && strcmp(re->name, name) == 0) raw_evict(r, re);
  re = next;
 }
 struct scaled_entry *se = r->scaled_head;
 while (se) {
  struct scaled_entry *next = se->next;
  if (se->is_photo && strcmp(se->name, name) == 0) scaled_evict(r, se);
  se = next;
 }
}

static uint64_t hash_raw_key(const char *name, int is_photo) {
 uint64_t h = fnv1a_init();
 h = fnv1a_add(h, name, strlen(name) + 1);
 h = fnv1a_add(h, &is_photo, sizeof is_photo);
 return h;
}

static uint64_t hash_scaled_key(const char *name, int is_photo, int dst_w, int dst_h, unsigned style) {
 uint64_t h = fnv1a_init();
 h = fnv1a_add(h, name, strlen(name) + 1);
 h = fnv1a_add(h, &is_photo, sizeof is_photo);
 h = fnv1a_add(h, &dst_w, sizeof dst_w);
 h = fnv1a_add(h, &dst_h, sizeof dst_h);
 h = fnv1a_add(h, &style, sizeof style);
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

static uint64_t hash_shape_key(uint32_t size, uint32_t weight, const char *lang, uint16_t len, const unsigned char *bytes) {
 uint64_t h = fnv1a_init();
 h = fnv1a_add(h, &size, sizeof size);
 h = fnv1a_add(h, &weight, sizeof weight);
 h = fnv1a_add(h, lang, strlen(lang) + 1);
 h = fnv1a_add(h, &len, sizeof len);
 h = fnv1a_add(h, bytes, len);
 return h;
}

/* ---- Diagnostics (stderr, a few lines per run, never per frame) ---- */

#ifdef ALVIDAA_FMTV_GL
/* Process-wide: after any direct-presentation failure every later raster stays on the CPU. */
static int g_direct_failed;
static int g_direct_reported;
#endif

static void gpu_report(struct fmtv_raster *r, int ok) {
#ifdef ALVIDAA_FMTV_GL
 int major = 0, minor = 0;
 unsigned platform = 0, err = 0;
 const char *step = "none";
 if (r->gl) fmtv_gl_info(r->gl, &major, &minor, &platform, &step, &err);
 const char *present = r->window ? "direct" : "readback";
 if (ok && r->gpu_state == 0) {
  fprintf(stderr, "fmtv-raster: gpu=active gl=%d.%d platform=0x%x present=%s\n", major, minor, platform, present);
  r->gpu_state = 1;
 } else if (!ok && r->gpu_state != 2) {
  if (r->gpu_state == 0 && fmtv_gl_env_disabled()) fprintf(stderr, "fmtv-raster: gpu=disabled\n");
  else if (!r->gl && g_direct_failed) fprintf(stderr, "fmtv-raster: gpu=off reason=earlier-direct-failure\n");
  else fprintf(stderr, "fmtv-raster: gpu=%s step=%s err=0x%x present=%s\n", r->gpu_state ? "fallback" : "unavailable",
               !r->gl ? "create" : strcmp(step, "ok") ? step : "draw", err, present);
  r->gpu_state = 2;
 }
#else
 (void)ok;
 if (r->gpu_state == 0) fprintf(stderr, "fmtv-raster: gpu=not-built\n");
 r->gpu_state = 2;
#endif
}

static void timing_report(const struct fmtv_raster *r) {
 if (!r->frames) return;
 char direct[96] = "", cpu[96] = "";
 if (r->cpu_present_frames)
  snprintf(cpu, sizeof cpu, " cpu_present_n=%u cpu_present_avg_ms=%.2f cpu_present_max_ms=%.2f", r->cpu_present_frames,
           (double)r->cpu_present_sum_ns / r->cpu_present_frames / 1e6, (double)r->cpu_present_max_ns / 1e6);
#ifdef ALVIDAA_FMTV_GL
 /* present_* is the FBO-to-window composite plus eglSwapBuffers, already inside avg/max_ms. */
 if (r->direct_frames)
  snprintf(direct, sizeof direct, " direct_frames=%u present_avg_ms=%.2f present_max_ms=%.2f age=%d",
           r->direct_frames, (double)r->present_sum_ns / r->direct_frames / 1e6, (double)r->present_max_ns / 1e6,
           r->buffer_age);
#endif
 fprintf(stderr, "fmtv-raster: frames=%u gpu_frames=%u first_ms=%.2f avg_ms=%.2f max_ms=%.2f%s%s\n",
         r->frames, r->gpu_frames, (double)r->first_ns / 1e6,
         (double)r->sum_ns / r->frames / 1e6, (double)r->max_ns / 1e6, direct, cpu);
#ifdef ALVIDAA_FMTV_GL
 /* Direct split. Times are ms: start/upload/decode cumulative; scene (excludes start, upload and
  * decode), pass, swap per direct frame; finish only with ALVIDAA_GPU_FINISH=1 (else scene and pass are
  * CPU submit time and swap absorbs the GPU wait). interval -1 unset, -2 refused; cfg is the config's min-max. */
 struct fmtv_gl_timing t;
 if (r->gl && r->direct_frames) {
  fmtv_gl_get_timing(r->gl, &t);
  uint64_t own = t.start_ns + t.upload_ns + t.decode_ns;
  uint64_t scene = r->scene_sum_ns + t.finish_ns;
  double n = r->direct_frames;
  fprintf(stderr, "fmtv-raster: gpu_ms start=%.2f upload=%.2f upload_first=%.2f decode=%.2f scene_avg=%.2f pass_avg=%.2f "
          "swap_avg=%.2f swap_max=%.2f finish=%d interval=%d cfg=%d-%d\n", (double)t.start_ns / 1e6, (double)t.upload_ns / 1e6,
          (double)t.upload_first_ns / 1e6, (double)t.decode_ns / 1e6, (scene > own ? (double)(scene - own) : 0) / n / 1e6,
          (double)t.pass_ns / n / 1e6, (double)t.swap_ns / n / 1e6, (double)t.swap_max_ns / 1e6, t.finish, t.interval,
          t.min_swap, t.max_swap);
 }
#endif
}

static uint64_t now_ns(void) {
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC, &t);
 return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

/* ---- Lifecycle ---- */

#ifdef ALVIDAA_FMTV_GL
static int gl_load_fra1_cb(void *ctx, const char *name, int is_photo,
                           const struct fmtv_gl_photo_sig *psig,
                           uint32_t *sw_out, uint32_t *sh_out,
                           int *opaque_out, uint32_t **pixels_out);
static int gl_render_glyph_cb(void *ctx, uint8_t font, uint32_t size,
                              uint32_t weight, uint32_t glyph_id,
                              int16_t *left_out, int16_t *top_out,
                              uint16_t *width_out, uint16_t *rows_out,
                              uint8_t **alpha_out);
#endif

struct fmtv_raster *fmtv_raster_open_fd(int assets) {
 struct stat directory;
 if (fstat(assets, &directory) || !S_ISDIR(directory.st_mode) ||
     (directory.st_mode & (S_IWGRP | S_IWOTH)) ||
     (directory.st_uid != 0 && directory.st_uid != getuid())) return NULL;
 struct fmtv_raster *r = calloc(1, sizeof *r);
 if (!r) return NULL;
 r->dir = -1;
 r->images = -1;
 r->dir = fcntl(assets, F_DUPFD_CLOEXEC, 11);
 if (r->dir < 0 || FT_Init_FreeType(&r->library)) goto fail;
 size_t n;
 unsigned char *list = load(r->dir, "fonts.list", 1024, &n);
 if (!list) goto fail;
 char *save = NULL, *line = strtok_r((char *)list, "\n", &save);
 size_t total = 0;
 while (line) {
  size_t len = strlen(line);
  if (r->count == MAX_FONTS || len < 5 || len > 84 ||
      !asset_key((unsigned char *)line, len - 4) ||
      (strcmp(line + len - 4, ".ttf") && strcmp(line + len - 4, ".otf"))) {
   free(list);
   goto fail;
  }
  unsigned char *bytes = load(r->dir, line, 32 * 1024 * 1024, &n);
  total += n;
  if (!bytes || total > 64 * 1024 * 1024) {
   free(bytes);
   free(list);
   goto fail;
  }
  if (FT_New_Memory_Face(r->library, bytes, (FT_Long)n, 0, &r->fonts[r->count])) {
   free(bytes);
   free(list);
   goto fail;
  }
  if (FT_HAS_MULTIPLE_MASTERS(r->fonts[r->count])) {
   FT_MM_Var *axes = NULL;
   if (!FT_Get_MM_Var(r->fonts[r->count], &axes)) {
    if (axes && axes->num_axis <= 16) r->axes[r->count] = axes;
    else if (axes) FT_Done_MM_Var(r->library, axes);
   }
  }
  r->font_bytes[r->count] = bytes;
  r->hb_fonts[r->count] = hb_ft_font_create_referenced(r->fonts[r->count]);
  if (!r->hb_fonts[r->count] || r->hb_fonts[r->count] == hb_font_get_empty()) {
   r->hb_fonts[r->count] = NULL;
   r->count++;
   free(list);
   goto fail;
  }
  r->count++;
  line = strtok_r(NULL, "\n", &save);
 }
 free(list);
 if (!r->count) goto fail;
 r->hb_buf = hb_buffer_create();
 if (!r->hb_buf || !hb_buffer_allocation_successful(r->hb_buf)) goto fail;
#ifdef ALVIDAA_FMTV_GL
 {
  unsigned axes_mask = 0;
  for (unsigned i = 0; i < r->count; i++) {
   if (r->axes[i]) axes_mask |= (1u << i);
  }
  r->gl = g_direct_failed ? NULL : fmtv_gl_create(r, axes_mask, gl_load_fra1_cb, gl_render_glyph_cb);
  if (!r->gl) r->gl_disabled = 1;
 }
#endif
 return r;
fail:
 fmtv_raster_close(r);
 return NULL;
}

struct fmtv_raster *fmtv_raster_open(const char *assets) {
 int fd = open(assets, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
 if (fd < 0) return NULL;
 struct fmtv_raster *r = fmtv_raster_open_fd(fd);
 close(fd);
 return r;
}

int fmtv_raster_images(struct fmtv_raster *r, int directory) {
 struct stat st;
 if (!r || fstat(directory, &st) || !S_ISDIR(st.st_mode) ||
     (st.st_mode & (S_IWGRP | S_IWOTH)) ||
     (st.st_uid != 0 && st.st_uid != getuid())) return -1;
 int fd = fcntl(directory, F_DUPFD_CLOEXEC, 11);
 if (fd < 0) return -1;
 if (r->images >= 0) close(r->images);
 r->images = fd;
 r->images_gen++;
 evict_all_photos(r);
#ifdef ALVIDAA_FMTV_GL
 if (r->gl) fmtv_gl_evict_all_photos(r->gl);
#endif
 return 0;
}

void fmtv_raster_close(struct fmtv_raster *r) {
 if (!r) return;
 timing_report(r);
#ifdef ALVIDAA_FMTV_GL
 if (r->gl) {
  fmtv_gl_destroy(r->gl);
  r->gl = NULL;
 }
#endif
 while (r->raw_tail) raw_evict(r, r->raw_tail);
 while (r->scaled_tail) scaled_evict(r, r->scaled_tail);
 while (r->glyph_tail) glyph_evict(r, r->glyph_tail);
 while (r->shape_tail) shape_evict(r, r->shape_tail);
 free(r->prev_cmds);
 free(r->curr_cmds);
 free(r->prev_bytes);
 free(r->curr_bytes);
 if (r->hb_buf) hb_buffer_destroy(r->hb_buf);
 for (unsigned i = 0; i < r->count; i++) {
  if (r->hb_fonts[i]) hb_font_destroy(r->hb_fonts[i]);
  if (r->axes[i]) FT_Done_MM_Var(r->library, r->axes[i]);
  if (r->fonts[i]) FT_Done_Face(r->fonts[i]);
  free(r->font_bytes[i]);
 }
 if (r->library) FT_Done_FreeType(r->library);
 if (r->dir >= 0) close(r->dir);
 if (r->images >= 0) close(r->images);
 free(r);
}

#ifdef ALVIDAA_FMTV_GL
/* Drops the GPU backend (window surface first) for the CPU path; the caller redraws in full. */
static void gl_fall_back(struct fmtv_raster *r) {
 gpu_report(r, 0);
 if (r->window) g_direct_failed = 1;
 r->window = NULL;
 r->on_window = 0;
 fmtv_gl_destroy(r->gl);
 r->gl = NULL;
 r->gl_disabled = 1;
 r->gl_fallbacks++;
}
#endif

void fmtv_raster_attach_window(struct fmtv_raster *r, void *window) {
#ifdef ALVIDAA_FMTV_GL
 if (!r || !window || window == r->window) return;
 fmtv_raster_detach_window(r);
 if (!r->gl || r->gl_disabled || !fmtv_gl_env_direct()) return;
 r->window = window; /* the EGL surface is created by the next draw, on the drawing thread */
 r->has_prev = 0;
#else
 (void)r;
 (void)window;
#endif
}

void fmtv_raster_note_present(struct fmtv_raster *r, uint64_t ns) {
 if (!r) return;
 r->cpu_present_frames++;
 r->cpu_present_sum_ns += ns;
 if (ns > r->cpu_present_max_ns) r->cpu_present_max_ns = ns;
}

void fmtv_raster_detach_window(struct fmtv_raster *r) {
#ifdef ALVIDAA_FMTV_GL
 if (!r || !r->window) return;
 r->has_prev = 0; /* pixels never received the direct frames */
 if (r->gl && fmtv_gl_detach_window(r->gl) < 0) gl_fall_back(r);
 r->window = NULL;
 r->on_window = 0;
#else
 (void)r;
#endif
}

int fmtv_raster_on_window(const struct fmtv_raster *r) {
#ifdef ALVIDAA_FMTV_GL
 return r && r->window && r->on_window;
#else
 (void)r;
 return 0;
#endif
}

const uint32_t *fmtv_raster_pixels(const struct fmtv_raster *r) { return r->pixels; }
unsigned fmtv_raster_missing(const struct fmtv_raster *r) { return r->missing; }
unsigned fmtv_raster_revision(const struct fmtv_raster *r) { return r->revision; }

/* ---- Pixel & Rectangle Drawing ---- */

static void pixel(struct fmtv_raster *r, int x, int y, uint32_t c, unsigned coverage) {
 if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return;
 unsigned a = (c >> 24) * coverage / 255;
 if (!a) return;
 if (a == 255) {
  r->pixels[(size_t)y * WIDTH + (size_t)x] = 0xff000000u | (c & 0xffffffu);
  return;
 }
 uint32_t old = r->pixels[(size_t)y * WIDTH + (size_t)x];
 unsigned inv = 255 - a;
 unsigned red   = (((c >> 16) & 255) * a + ((old >> 16) & 255) * inv + 127) / 255;
 unsigned green = (((c >> 8)  & 255) * a + ((old >> 8)  & 255) * inv + 127) / 255;
 unsigned blue  = ((c         & 255) * a + (old         & 255) * inv + 127) / 255;
 r->pixels[(size_t)y * WIDTH + (size_t)x] = 0xff000000u | (red << 16) | (green << 8) | blue;
}

static void rectangle_clipped(struct fmtv_raster *r, int x, int y, int w, int h,
                              uint32_t c, int radius, uint32_t bottom,
                              int dx0, int dy0, int dx1, int dy1) {
 if (radius > w / 2) radius = w / 2;
 if (radius > h / 2) radius = h / 2;
 int j0 = dy0 > y ? dy0 - y : 0;
 int j1 = dy1 < y + h ? dy1 - y : h;
 if (j0 >= j1) return;
 int grad = (c != bottom && h > 1);
 for (int j = j0; j < j1; j++) {
  uint32_t row = c;
  if (grad) {
   row = 0;
   for (unsigned shift = 0; shift < 32; shift += 8) {
    unsigned a = (c >> shift) & 255, b = (bottom >> shift) & 255;
    row |= ((a * (unsigned)(h - 1 - j) + b * (unsigned)j) / (unsigned)(h - 1)) << shift;
   }
  }
  unsigned a = row >> 24;
  if (!a) continue;
  int inset = 0;
  if (radius && (j < radius || j >= h - radius)) {
   double dy = j < radius ? radius - j - 0.5 : j - (h - radius) + 0.5;
   inset = (int)ceil(radius - sqrt((double)radius * (double)radius - dy * dy));
  }
  int i0 = inset;
  if (dx0 - x > i0) i0 = dx0 - x;
  int i1 = w - inset;
  if (dx1 - x < i1) i1 = dx1 - x;
  if (i0 >= i1) continue;
  uint32_t *dst = r->pixels + (size_t)(y + j) * WIDTH + (size_t)x;
  if (a == 255) {
   uint32_t solid = 0xff000000u | (row & 0xffffffu);
   for (int i = i0; i < i1; i++) dst[i] = solid;
  } else {
   unsigned inv = 255 - a;
   unsigned sr = ((row >> 16) & 255) * a + 127;
   unsigned sg = ((row >> 8)  & 255) * a + 127;
   unsigned sb = (row         & 255) * a + 127;
   for (int i = i0; i < i1; i++) {
    uint32_t old = dst[i];
    unsigned red   = (sr + ((old >> 16) & 255) * inv) / 255;
    unsigned green = (sg + ((old >> 8)  & 255) * inv) / 255;
    unsigned blue  = (sb + (old         & 255) * inv) / 255;
    dst[i] = 0xff000000u | (red << 16) | (green << 8) | blue;
   }
  }
 }
}

/* ---- UTF-8, Font State, Glyph Cache & Shape Cache ---- */

static unsigned utf8(const unsigned char *s, size_t n, size_t *used) {
 if (!n) { *used = 0; return 0; }
 unsigned c = s[0], v;
 size_t k;
 if (c < 128) { *used = 1; return c; }
 if (c >= 194 && c <= 223) { k = 2; v = c & 31; }
 else if (c >= 224 && c <= 239) { k = 3; v = c & 15; }
 else if (c >= 240 && c <= 244) { k = 4; v = c & 7; }
 else { *used = 0; return 0; }
 if (k > n) { *used = 0; return 0; }
 for (size_t i = 1; i < k; i++) {
  if ((s[i] & 192) != 128) { *used = 0; return 0; }
  v = v * 64 + (s[i] & 63);
 }
 if ((k == 3 && v < 2048) || (k == 4 && v < 65536) ||
     (v >= 0xd800 && v <= 0xdfff) || v > 0x10ffff) {
  *used = 0;
  return 0;
 }
 *used = k;
 return v;
}

static unsigned font_for(struct fmtv_raster *r, unsigned code) {
 for (unsigned i = 0; i < r->count; i++) {
  if (FT_Get_Char_Index(r->fonts[i], code)) return i;
 }
 return 0;
}

static int ensure_face_state(struct fmtv_raster *r, unsigned font, unsigned size, unsigned weight) {
 FT_Face face = r->fonts[font];
 int changed = 0;
 if (r->axes[font] && (r->sizes[font] != size || r->weights[font] != weight)) {
  FT_MM_Var *axes = r->axes[font];
  FT_Fixed coords[16];
  for (unsigned i = 0; i < axes->num_axis; i++) {
   FT_Var_Axis *a = &axes->axis[i];
   FT_Fixed value = a->def;
   if (a->tag == FT_MAKE_TAG('w', 'g', 'h', 't')) value = (FT_Fixed)weight * 65536;
   if (a->tag == FT_MAKE_TAG('o', 'p', 's', 'z')) value = (FT_Fixed)size * 65536;
   coords[i] = value < a->minimum ? a->minimum : value > a->maximum ? a->maximum : value;
  }
  if (FT_Set_Var_Design_Coordinates(face, axes->num_axis, coords)) return -1;
  r->sizes[font] = size;
  r->weights[font] = weight;
  changed = 1;
 }
 if (r->pixel_sizes[font] != size) {
  if (FT_Set_Pixel_Sizes(face, 0, size)) return -1;
  r->pixel_sizes[font] = size;
  changed = 1;
 }
 if (changed) hb_ft_font_changed(r->hb_fonts[font]);
 return 0;
}

static const struct glyph_entry *get_glyph(struct fmtv_raster *r, uint8_t font,
                                           uint32_t size, uint32_t weight, uint32_t glyph_id,
                                           struct glyph_entry *fallback_out) {
 uint32_t eff_weight = r->axes[font] ? weight : 0;
 uint64_t h = hash_glyph_key(font, size, eff_weight, glyph_id);
 size_t b = (size_t)(h & (GLYPH_BUCKETS - 1u));
 for (struct glyph_entry *e = r->glyph_buckets[b]; e; e = e->hnext) {
  if (e->hash == h && e->font == font && e->size == size &&
      e->eff_weight == eff_weight && e->glyph_id == glyph_id) {
   LRU_TOUCH(r->glyph_head, r->glyph_tail, e);
   return e;
  }
 }
 if (ensure_face_state(r, font, size, weight) < 0) return NULL;
 FT_Face face = r->fonts[font];
 if (FT_Load_Glyph(face, glyph_id, FT_LOAD_DEFAULT) ||
     FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) return NULL;
 FT_GlyphSlot glyph = face->glyph;
 FT_Bitmap *bitmap = &glyph->bitmap;
 if (bitmap->pixel_mode != FT_PIXEL_MODE_GRAY && bitmap->rows) return NULL;

 size_t pbytes = (size_t)bitmap->width * (size_t)bitmap->rows;
 uint8_t *alpha = NULL;
 if (pbytes) {
  alpha = malloc(pbytes);
  if (!alpha) return NULL;
  for (unsigned row = 0; row < bitmap->rows; row++) {
   memcpy(alpha + (size_t)row * bitmap->width,
          bitmap->buffer + (ptrdiff_t)row * bitmap->pitch,
          bitmap->width);
  }
 }

 if (pbytes <= MAX_GLYPH_BYTES) {
  while ((r->glyph_entries >= MAX_GLYPH_ENTRIES || r->glyph_bytes + pbytes > MAX_GLYPH_BYTES) &&
         r->glyph_tail) {
   glyph_evict(r, r->glyph_tail);
  }
  struct glyph_entry *e = calloc(1, sizeof *e);
  if (e) {
   e->hash = h;
   e->font = font;
   e->size = size;
   e->eff_weight = eff_weight;
   e->glyph_id = glyph_id;
   e->left = (int16_t)glyph->bitmap_left;
   e->top = (int16_t)glyph->bitmap_top;
   e->width = (uint16_t)bitmap->width;
   e->rows = (uint16_t)bitmap->rows;
   e->bytes = pbytes;
   e->alpha = alpha;
   e->hnext = r->glyph_buckets[b];
   r->glyph_buckets[b] = e;
   LRU_PUSH_HEAD(r->glyph_head, r->glyph_tail, e);
   r->glyph_bytes += pbytes;
   r->glyph_entries++;
   return e;
  }
 }

 memset(fallback_out, 0, sizeof *fallback_out);
 fallback_out->left = (int16_t)glyph->bitmap_left;
 fallback_out->top = (int16_t)glyph->bitmap_top;
 fallback_out->width = (uint16_t)bitmap->width;
 fallback_out->rows = (uint16_t)bitmap->rows;
 fallback_out->bytes = pbytes;
 fallback_out->alpha = alpha;
 return fallback_out;
}

static int shape_run(struct fmtv_raster *r, const unsigned char *s, size_t n,
                     unsigned size, unsigned weight, const char *lang,
                     struct shaped_glyph **out_glyphs, uint32_t *out_count,
                     int *out_extent, unsigned *out_missing) {
 size_t at = 0;
 int rel_pen = 0, rel_baseline = (int)size;
 unsigned missing = 0;
 uint32_t count = 0, cap = 0;
 struct shaped_glyph *glyphs = NULL;

 while (at < n) {
  size_t step;
  unsigned code = utf8(s + at, n - at, &step);
  if (!step || !code) { free(glyphs); return -1; }
  if (code == '\n') {
   at += step;
   rel_pen = 0;
   rel_baseline += (int)size * 5 / 4;
   continue;
  }
  unsigned font = font_for(r, code);
  size_t end = at + step;
  while (end < n) {
   code = utf8(s + end, n - end, &step);
   if (!step || !code) { free(glyphs); return -1; }
   if (code == '\n' || font_for(r, code) != font) break;
   end += step;
  }
  if (ensure_face_state(r, font, size, weight) < 0) { free(glyphs); return -1; }
  hb_buffer_reset(r->hb_buf);
  hb_buffer_add_utf8(r->hb_buf, (const char *)s + at, (int)(end - at), 0, (int)(end - at));
  if (lang[0]) hb_buffer_set_language(r->hb_buf, hb_language_from_string(lang, -1));
  hb_buffer_guess_segment_properties(r->hb_buf);
  hb_shape(r->hb_fonts[font], r->hb_buf, NULL, 0);
  if (!hb_buffer_allocation_successful(r->hb_buf)) { free(glyphs); return -1; }

  unsigned gcount;
  hb_glyph_info_t *info = hb_buffer_get_glyph_infos(r->hb_buf, &gcount);
  hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(r->hb_buf, NULL);
  if (count + gcount > cap) {
   uint32_t ncap = cap ? cap * 2 : 32;
   while (ncap < count + gcount) ncap *= 2;
   struct shaped_glyph *ng = realloc(glyphs, (size_t)ncap * sizeof *ng);
   if (!ng) { free(glyphs); return -1; }
   glyphs = ng;
   cap = ncap;
  }
  for (unsigned g = 0; g < gcount; g++) {
   if (!info[g].codepoint) missing++;
   glyphs[count++] = (struct shaped_glyph){
    .font = (uint8_t)font,
    .glyph_id = info[g].codepoint,
    .rel_pen = rel_pen,
    .rel_baseline = rel_baseline,
    .x_off = pos[g].x_offset / 64,
    .y_off = pos[g].y_offset / 64,
   };
   rel_pen += pos[g].x_advance / 64;
  }
  at = end;
 }
 *out_glyphs = glyphs;
 *out_count = count;
 *out_extent = rel_pen;
 *out_missing = missing;
 return 0;
}

static const struct shape_entry *get_shape(struct fmtv_raster *r, const unsigned char *s, size_t n,
                                           unsigned size, unsigned weight, const char *lang,
                                           struct shape_entry *fallback_out) {
 if (n <= 256) {
  uint64_t h = hash_shape_key(size, weight, lang, (uint16_t)n, s);
  size_t b = (size_t)(h & (SHAPE_BUCKETS - 1u));
  for (struct shape_entry *e = r->shape_buckets[b]; e; e = e->hnext) {
   if (e->hash == h && e->size == size && e->weight == weight &&
       e->len == (uint16_t)n && strcmp(e->lang, lang) == 0 &&
       (!n || memcmp(e->bytes, s, n) == 0)) {
    LRU_TOUCH(r->shape_head, r->shape_tail, e);
    return e;
   }
  }
 }

 struct shaped_glyph *glyphs = NULL;
 uint32_t count = 0;
 int extent = 0;
 unsigned missing = 0;
 if (shape_run(r, s, n, size, weight, lang, &glyphs, &count, &extent, &missing) < 0) return NULL;

 if (n <= 256) {
  size_t entry_bytes = sizeof(struct shape_entry) + (size_t)count * sizeof(struct shaped_glyph);
  if (entry_bytes <= MAX_SHAPE_BYTES) {
   while ((r->shape_entries >= MAX_SHAPE_ENTRIES || r->shape_bytes + entry_bytes > MAX_SHAPE_BYTES) &&
          r->shape_tail) {
    shape_evict(r, r->shape_tail);
   }
   struct shape_entry *e = calloc(1, sizeof *e);
   if (e) {
    e->hash = hash_shape_key(size, weight, lang, (uint16_t)n, s);
    e->size = size;
    e->weight = weight;
    snprintf(e->lang, sizeof e->lang, "%s", lang);
    e->len = (uint16_t)n;
    if (n) memcpy(e->bytes, s, n);
    e->extent = extent;
    e->missing = missing;
    e->count = count;
    e->byte_size = entry_bytes;
    e->glyphs = glyphs;
    size_t b = (size_t)(e->hash & (SHAPE_BUCKETS - 1u));
    e->hnext = r->shape_buckets[b];
    r->shape_buckets[b] = e;
    LRU_PUSH_HEAD(r->shape_head, r->shape_tail, e);
    r->shape_bytes += entry_bytes;
    r->shape_entries++;
    return e;
   }
  }
 }

 memset(fallback_out, 0, sizeof *fallback_out);
 fallback_out->extent = extent;
 fallback_out->missing = missing;
 fallback_out->count = count;
 fallback_out->glyphs = glyphs;
 return fallback_out;
}

static int text_clipped(struct fmtv_raster *r, const unsigned char *s, size_t n,
                        int x, int y, int w, int h, uint32_t c,
                        unsigned size, unsigned weight, const char *lang,
                        int aligned, int right_align,
                        const struct shaped_glyph *pre_glyphs, uint32_t pre_count, int pre_extent,
                        int dx0, int dy0, int dx1, int dy1) {
 struct shape_entry fb_shape;
 fb_shape.glyphs = NULL;
 const struct shaped_glyph *glyphs = pre_glyphs;
 uint32_t count = pre_count;
 int extent = pre_extent;

 if (!glyphs && n > 0) {
  const struct shape_entry *se = get_shape(r, s, n, size, weight, lang, &fb_shape);
  if (!se) return -1;
  glyphs = se->glyphs;
  count = se->count;
  extent = se->extent;
 }

 if (aligned) {
  if (extent < 0) { free(fb_shape.glyphs); return -1; }
  unsigned shift = extent < w ? ((unsigned)w - (unsigned)extent) / (right_align ? 1u : 2u) : 0u;
  x += (int)shift;
  w -= (int)shift;
 }

 int cx0 = x > dx0 ? x : dx0;
 int cx1 = x + w < dx1 ? x + w : dx1;
 int cy0 = y > dy0 ? y : dy0;
 int cy1 = y + h < dy1 ? y + h : dy1;
 if (cx0 >= cx1 || cy0 >= cy1) {
  free(fb_shape.glyphs);
  return 0;
 }

 unsigned ca = c >> 24;
 unsigned cr = (c >> 16) & 255;
 unsigned cg = (c >> 8) & 255;
 unsigned cb = c & 255;
 uint32_t solid = 0xff000000u | (c & 0xffffffu);

 for (uint32_t g = 0; g < count; g++) {
  const struct shaped_glyph *sg = &glyphs[g];
  struct glyph_entry fb_glyph;
  fb_glyph.alpha = NULL;
  const struct glyph_entry *ge = get_glyph(r, sg->font, size, weight, sg->glyph_id, &fb_glyph);
  if (!ge) { free(fb_shape.glyphs); return -1; }
  if (!ge->alpha || !ge->width || !ge->rows) {
   free(fb_glyph.alpha);
   continue;
  }
  int gx = x + sg->rel_pen + ge->left + sg->x_off;
  int gy = y + sg->rel_baseline - ge->top - sg->y_off;
  int rx0 = gx > cx0 ? gx : cx0;
  int rx1 = gx + (int)ge->width < cx1 ? gx + (int)ge->width : cx1;
  int ry0 = gy > cy0 ? gy : cy0;
  int ry1 = gy + (int)ge->rows < cy1 ? gy + (int)ge->rows : cy1;
  if (rx0 < rx1 && ry0 < ry1 && ca > 0) {
   for (int py = ry0; py < ry1; py++) {
    const uint8_t *arow = ge->alpha + (size_t)(py - gy) * ge->width + (size_t)(rx0 - gx);
    uint32_t *prow = r->pixels + (size_t)py * WIDTH + (size_t)rx0;
    int cnt = rx1 - rx0;
    for (int k = 0; k < cnt; k++) {
     unsigned cov = arow[k];
     if (!cov) continue;
     unsigned a = ca * cov / 255;
     if (!a) continue;
     if (a == 255) {
      prow[k] = solid;
     } else {
      uint32_t old = prow[k];
      unsigned inv = 255 - a;
      unsigned red   = (cr * a + ((old >> 16) & 255) * inv + 127) / 255;
      unsigned green = (cg * a + ((old >> 8)  & 255) * inv + 127) / 255;
      unsigned blue  = (cb * a + (old         & 255) * inv + 127) / 255;
      prow[k] = 0xff000000u | (red << 16) | (green << 8) | blue;
     }
    }
   }
  }
  free(fb_glyph.alpha);
 }
 free(fb_shape.glyphs);
 return 0;
}

/* ---- Image Caches & Picture Drawing ---- */

static const struct raw_entry *get_raw_image(struct fmtv_raster *r, const char *name,
                                             int is_photo, const struct photo_sig *psig,
                                             struct raw_entry *fallback_out, int *err_out) {
 *err_out = 0;
 if (is_photo && !psig->valid) {
  evict_photo_by_name(r, name);
  return NULL;
 }
 uint64_t h = hash_raw_key(name, is_photo);
 size_t b = (size_t)(h & (RAW_BUCKETS - 1u));
 for (struct raw_entry *e = r->raw_buckets[b]; e; e = e->hnext) {
  if (e->hash == h && e->is_photo == is_photo && strcmp(e->name, name) == 0) {
   if (!is_photo || psig_equal(&e->psig, psig)) {
    LRU_TOUCH(r->raw_head, r->raw_tail, e);
    return e;
   }
   evict_photo_by_name(r, name);
   break;
  }
 }

 size_t len;
 unsigned char *bytes = load(is_photo ? r->images : r->dir, name, 12 + 1920 * 1080 * 4, &len);
 if (!bytes) {
  if (is_photo) evict_photo_by_name(r, name);
  return NULL;
 }
 if (len < 12 || memcmp(bytes, "FRA1", 4)) {
  free(bytes);
  if (is_photo) evict_photo_by_name(r, name);
  *err_out = -1;
  return NULL;
 }
 uint32_t sw = word(bytes + 4), sh = word(bytes + 8);
 if (!sw || !sh || sw > WIDTH || sh > HEIGHT || len != 12 + (size_t)sw * sh * 4) {
  free(bytes);
  if (is_photo) evict_photo_by_name(r, name);
  *err_out = -1;
  return NULL;
 }

 size_t count = (size_t)sw * (size_t)sh;
 size_t pbytes = count * sizeof(uint32_t);
 uint32_t *pixels = malloc(pbytes);
 if (!pixels) { free(bytes); *err_out = -1; return NULL; }
 int opaque = 1;
 const unsigned char *src = bytes + 12;
 for (size_t i = 0; i < count; i++) {
  uint32_t px = word(src + i * 4);
  pixels[i] = px;
  if ((px >> 24) != 255) opaque = 0;
 }
 free(bytes);

 if (pbytes <= MAX_RAW_BYTES) {
  while ((r->raw_entries >= MAX_RAW_ENTRIES || r->raw_bytes + pbytes > MAX_RAW_BYTES) &&
         r->raw_tail) {
   raw_evict(r, r->raw_tail);
  }
  struct raw_entry *e = calloc(1, sizeof *e);
  if (e) {
   e->hash = h;
   snprintf(e->name, sizeof e->name, "%s", name);
   e->is_photo = is_photo;
   e->psig = *psig;
   e->sw = sw;
   e->sh = sh;
   e->opaque = opaque;
   e->bytes = pbytes;
   e->pixels = pixels;
   e->hnext = r->raw_buckets[b];
   r->raw_buckets[b] = e;
   LRU_PUSH_HEAD(r->raw_head, r->raw_tail, e);
   r->raw_bytes += pbytes;
   r->raw_entries++;
   return e;
  }
 }

 memset(fallback_out, 0, sizeof *fallback_out);
 fallback_out->sw = sw;
 fallback_out->sh = sh;
 fallback_out->opaque = opaque;
 fallback_out->bytes = pbytes;
 fallback_out->pixels = pixels;
 return fallback_out;
}

static const struct scaled_entry *lookup_scaled_image(struct fmtv_raster *r, const char *name,
                                                      int is_photo, const struct photo_sig *psig,
                                                      int dst_w, int dst_h, unsigned style) {
 uint64_t h = hash_scaled_key(name, is_photo, dst_w, dst_h, style);
 size_t b = (size_t)(h & (SCALED_BUCKETS - 1u));
 for (struct scaled_entry *e = r->scaled_buckets[b]; e; e = e->hnext) {
  if (e->hash == h && e->is_photo == is_photo && e->dst_w == dst_w &&
      e->dst_h == dst_h && e->style == style && strcmp(e->name, name) == 0) {
   if (!is_photo || psig_equal(&e->psig, psig)) {
    LRU_TOUCH(r->scaled_head, r->scaled_tail, e);
    return e;
   }
   evict_photo_by_name(r, name);
   return NULL;
  }
 }
 return NULL;
}

static void insert_scaled_image(struct fmtv_raster *r, const char *name, int is_photo,
                                const struct photo_sig *psig, int dst_w, int dst_h,
                                unsigned style, int off_x, int off_y, int rw, int rh,
                                uint32_t *argb) {
 size_t pbytes = (size_t)rw * (size_t)rh * sizeof(uint32_t);
 if (pbytes > MAX_SCALED_SINGLE) { free(argb); return; }
 while ((r->scaled_entries >= MAX_SCALED_ENTRIES || r->scaled_bytes + pbytes > MAX_SCALED_BYTES) &&
        r->scaled_tail) {
  scaled_evict(r, r->scaled_tail);
 }
 struct scaled_entry *e = calloc(1, sizeof *e);
 if (!e) { free(argb); return; }
 e->hash = hash_scaled_key(name, is_photo, dst_w, dst_h, style);
 snprintf(e->name, sizeof e->name, "%s", name);
 e->is_photo = is_photo;
 e->psig = *psig;
 e->dst_w = dst_w;
 e->dst_h = dst_h;
 e->style = style;
 e->off_x = off_x;
 e->off_y = off_y;
 e->rw = rw;
 e->rh = rh;
 e->bytes = pbytes;
 e->argb = argb;
 size_t b = (size_t)(e->hash & (SCALED_BUCKETS - 1u));
 e->hnext = r->scaled_buckets[b];
 r->scaled_buckets[b] = e;
 LRU_PUSH_HEAD(r->scaled_head, r->scaled_tail, e);
 r->scaled_bytes += pbytes;
 r->scaled_entries++;
}

static void blit_scaled(struct fmtv_raster *r, int x, int y, int w, int h,
                        const uint32_t *argb, uint32_t tint,
                        int dx0, int dy0, int dx1, int dy1) {
 int rx0 = x > dx0 ? x : dx0;
 int rx1 = x + w < dx1 ? x + w : dx1;
 int ry0 = y > dy0 ? y : dy0;
 int ry1 = y + h < dy1 ? y + h : dy1;
 if (rx0 >= rx1 || ry0 >= ry1) return;
 for (int py = ry0; py < ry1; py++) {
  const uint32_t *src = argb + (size_t)(py - y) * (size_t)w + (size_t)(rx0 - x);
  uint32_t *dst = r->pixels + (size_t)py * WIDTH + (size_t)rx0;
  int cnt = rx1 - rx0;
  for (int k = 0; k < cnt; k++) {
   uint32_t c = src[k];
   unsigned ca = c >> 24;
   if (!ca) continue;
   if (tint) {
    ca = (tint >> 24) * ca / 255;
    if (!ca) continue;
    c = (tint & 0xffffffu) | (ca << 24);
   }
   if (ca == 255) {
    dst[k] = c;
   } else {
    uint32_t old = dst[k];
    unsigned inv = 255 - ca;
    unsigned red   = (((c >> 16) & 255) * ca + ((old >> 16) & 255) * inv + 127) / 255;
    unsigned green = (((c >> 8)  & 255) * ca + ((old >> 8)  & 255) * inv + 127) / 255;
    unsigned blue  = ((c         & 255) * ca + (old         & 255) * inv + 127) / 255;
    dst[k] = 0xff000000u | (red << 16) | (green << 8) | blue;
   }
  }
 }
}

static uint32_t bilinear_sample(const struct raw_entry *raw, unsigned cx, unsigned cy,
                                unsigned cw, unsigned ch, int rw, int rh, int i, int j) {
 unsigned sw = raw->sw, sh = raw->sh;
 int fx = (int)(cx * 256) + (int)(((uint64_t)(2 * i + 1) * cw * 128) / (unsigned)rw) - 128;
 int fy = (int)(cy * 256) + (int)(((uint64_t)(2 * j + 1) * ch * 128) / (unsigned)rh) - 128;
 if (fx < 0) fx = 0;
 if (fy < 0) fy = 0;
 if (fx > (int)(sw - 1) * 256) fx = (int)(sw - 1) * 256;
 if (fy > (int)(sh - 1) * 256) fy = (int)(sh - 1) * 256;
 unsigned sx = (unsigned)fx >> 8, sy = (unsigned)fy >> 8;
 unsigned sx1 = sx + 1 < sw ? sx + 1 : sx;
 unsigned sy1 = sy + 1 < sh ? sy + 1 : sy;
 unsigned tx = (unsigned)fx & 255, ty = (unsigned)fy & 255;
 unsigned weights[4] = {(256 - tx) * (256 - ty), tx * (256 - ty), (256 - tx) * ty, tx * ty};
 size_t offsets[4] = {(size_t)sy * sw + sx, (size_t)sy * sw + sx1,
                      (size_t)sy1 * sw + sx, (size_t)sy1 * sw + sx1};
 uint32_t a = 0, red = 0, green = 0, blue = 0;
 for (unsigned k = 0; k < 4; k++) {
  uint32_t c = raw->pixels[offsets[k]], wa = weights[k] * (c >> 24);
  a += wa;
  red += wa * ((c >> 16) & 255);
  green += wa * ((c >> 8) & 255);
  blue += wa * (c & 255);
 }
 if (!a) return 0;
 return ((a + 32768) >> 16) << 24 | (red / a) << 16 | (green / a) << 8 | (blue / a);
}

static int picture_clipped(struct fmtv_raster *r, const unsigned char *key, size_t n,
                           int x, int y, int w, int h, uint32_t tint, unsigned style,
                           int animated, const struct photo_sig *pre_psig,
                           int dx0, int dy0, int dx1, int dy1) {
 if (!asset_key(key, n)) return -1;
 char name[90];
 memcpy(name, key, n);
 memcpy(name + n, ".rgba", 6);
 int is_photo = (n >= 6 && memcmp(key, "photo_", 6) == 0);
 struct photo_sig psig;
 if (is_photo) {
  if (pre_psig) psig = *pre_psig;
  else stat_photo(r->images, r->images_gen, name, &psig);
  if (!psig.valid) {
   evict_photo_by_name(r, name);
   return 0;
  }
 } else {
  memset(&psig, 0, sizeof psig);
 }

 if (!animated) {
  const struct scaled_entry *se = lookup_scaled_image(r, name, is_photo, &psig, w, h, style);
  if (se) {
   blit_scaled(r, x + se->off_x, y + se->off_y, se->rw, se->rh, se->argb, tint, dx0, dy0, dx1, dy1);
   return 0;
  }
 }

 struct raw_entry fb_raw;
 fb_raw.pixels = NULL;
 int raw_err = 0;
 const struct raw_entry *raw = get_raw_image(r, name, is_photo, &psig, &fb_raw, &raw_err);
 if (!raw) return raw_err;

 if (!animated && !tint && !style && raw->sw == (unsigned)w && raw->sh == (unsigned)h && raw->opaque) {
  int rx0 = x > dx0 ? x : dx0;
  int rx1 = x + w < dx1 ? x + w : dx1;
  int ry0 = y > dy0 ? y : dy0;
  int ry1 = y + h < dy1 ? y + h : dy1;
  if (rx0 < rx1 && ry0 < ry1) {
   int cnt = rx1 - rx0;
   for (int py = ry0; py < ry1; py++) {
    const uint32_t *src = raw->pixels + (size_t)(py - y) * raw->sw + (size_t)(rx0 - x);
    uint32_t *dst = r->pixels + (size_t)py * WIDTH + (size_t)rx0;
    memcpy(dst, src, (size_t)cnt * sizeof(uint32_t));
   }
  }
  free(fb_raw.pixels);
  return 0;
 }

 unsigned sw = raw->sw, sh = raw->sh;
 unsigned cw = sw, ch = sh, cx = 0, cy = 0, radius = style & 255;
 int off_x = 0, off_y = 0, rw = w, rh = h;
 if (style & 256) {
  if ((uint64_t)w * sh > (uint64_t)h * sw) ch = sw * (unsigned)h / (unsigned)w;
  else cw = sh * (unsigned)w / (unsigned)h;
  if (!cw) cw = 1;
  if (!ch) ch = 1;
  cx = (sw - cw) / 2;
  cy = (sh - ch) / 2;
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
  unsigned zoom = (style >> 16) & 255, pan = style >> 24;
  unsigned zw = cw * 1000 / (1000 + zoom), zh = ch * 1000 / (1000 + zoom);
  if (!zw) zw = 1;
  if (!zh) zh = 1;
  cx += (cw - zw) * pan / 100;
  cy += (ch - zh) / 2;
  cw = zw;
  ch = zh;
 }
 if (radius > (unsigned)rw / 2) radius = (unsigned)rw / 2;
 if (radius > (unsigned)rh / 2) radius = (unsigned)rh / 2;

 if (!animated && (size_t)rw * (size_t)rh * sizeof(uint32_t) <= MAX_SCALED_SINGLE) {
  uint32_t *argb = calloc((size_t)rw * (size_t)rh, sizeof(uint32_t));
  if (argb) {
   for (int j = 0; j < rh; j++) {
    int dy = j < (int)radius ? (int)radius - j - 1 : j >= rh - (int)radius ? j - rh + (int)radius : 0;
    int dy2 = dy * dy;
    for (int i = 0; i < rw; i++) {
     int dx = i < (int)radius ? (int)radius - i - 1 : i >= rw - (int)radius ? i - rw + (int)radius : 0;
     if (dx * dx + dy2 > (int)(radius * radius)) continue;
     argb[(size_t)j * (size_t)rw + (size_t)i] = bilinear_sample(raw, cx, cy, cw, ch, rw, rh, i, j);
    }
   }
   blit_scaled(r, x + off_x, y + off_y, rw, rh, argb, tint, dx0, dy0, dx1, dy1);
   insert_scaled_image(r, name, is_photo, &psig, w, h, style, off_x, off_y, rw, rh, argb);
   free(fb_raw.pixels);
   return 0;
  }
 }

 int px0 = x + off_x;
 int py0 = y + off_y;
 int rx0 = px0 > dx0 ? px0 : dx0;
 int rx1 = px0 + rw < dx1 ? px0 + rw : dx1;
 int ry0 = py0 > dy0 ? py0 : dy0;
 int ry1 = py0 + rh < dy1 ? py0 + rh : dy1;
 for (int py = ry0; py < ry1; py++) {
  int j = py - py0;
  int dy = j < (int)radius ? (int)radius - j - 1 : j >= rh - (int)radius ? j - rh + (int)radius : 0;
  int dy2 = dy * dy;
  for (int px = rx0; px < rx1; px++) {
   int i = px - px0;
   int dx = i < (int)radius ? (int)radius - i - 1 : i >= rw - (int)radius ? i - rw + (int)radius : 0;
   if (dx * dx + dy2 > (int)(radius * radius)) continue;
   uint32_t c = bilinear_sample(raw, cx, cy, cw, ch, rw, rh, i, j);
   if (!(c >> 24)) continue;
   if (animated) c = (c & 0xffffffu) | ((tint * (c >> 24) / 255) << 24);
   else if (tint) c = (tint & 0xffffffu) | (((tint >> 24) * (c >> 24) / 255) << 24);
   pixel(r, px, py, c, 255);
  }
 }
 free(fb_raw.pixels);
 return 0;
}

/* ---- Scene Diff & Dirty Rects ---- */

static int cmds_equal(const unsigned char *pb, const struct scene_cmd *a,
                      const unsigned char *cb, const struct scene_cmd *b) {
 if (a->hash != b->hash || a->op != b->op || a->n != b->n) return 0;
 if (memcmp(pb + a->offset, cb + b->offset, (size_t)32 + a->n) != 0) return 0;
 if (a->op == 2 || a->op == 6 || a->op == 7) {
  if (strcmp(a->lang, b->lang) != 0) return 0;
 }
 if (a->is_photo != b->is_photo) return 0;
 if (a->is_photo && !psig_equal(&a->psig, &b->psig)) return 0;
 return 1;
}

static void dirty_add_rect(struct dirty_list *dl, int x0, int y0, int x1, int y1) {
 if (dl->full || x0 >= x1 || y0 >= y1) return;
restart:
 for (int k = 0; k < dl->count; k++) {
  struct rect *d = &dl->rects[k];
  if (x0 >= d->x0 && y0 >= d->y0 && x1 <= d->x1 && y1 <= d->y1) return;
  int overlap = (x0 < d->x1 && d->x0 < x1 && y0 < d->y1 && d->y0 < y1);
  int aligned_adj = ((x0 == d->x1 || x1 == d->x0) && y0 == d->y0 && y1 == d->y1) ||
                    ((y0 == d->y1 || y1 == d->y0) && x0 == d->x0 && x1 == d->x1);
  if (overlap || aligned_adj) {
   if (d->x0 < x0) x0 = d->x0;
   if (d->y0 < y0) y0 = d->y0;
   if (d->x1 > x1) x1 = d->x1;
   if (d->y1 > y1) y1 = d->y1;
   dl->rects[k] = dl->rects[--dl->count];
   goto restart;
  }
 }
 if (dl->count >= MAX_DIRTY_RECTS) {
  dl->full = 1;
  dl->count = 1;
  dl->rects[0] = (struct rect){0, 0, WIDTH, HEIGHT};
  return;
 }
 dl->rects[dl->count++] = (struct rect){x0, y0, x1, y1};
}

static void dirty_add_cmd(struct dirty_list *dl, const struct scene_cmd *cmd) {
 dirty_add_rect(dl, (int)cmd->x, (int)cmd->y, (int)(cmd->x + cmd->w), (int)(cmd->y + cmd->h));
}

static int ensure_draw_buffers(struct fmtv_raster *r, uint32_t count, size_t length) {
 if (length > r->curr_bytes_cap) {
  size_t ncap = r->curr_bytes_cap ? r->curr_bytes_cap : 4096;
  while (ncap < length) ncap *= 2;
  unsigned char *nb = realloc(r->curr_bytes, ncap);
  if (!nb) return -1;
  r->curr_bytes = nb;
  r->curr_bytes_cap = ncap;
 }
 if (count > r->curr_cap) {
  size_t ncap = r->curr_cap ? r->curr_cap : 64;
  while (ncap < count) ncap *= 2;
  struct scene_cmd *nc = realloc(r->curr_cmds, ncap * sizeof *nc);
  if (!nc) return -1;
  r->curr_cmds = nc;
  r->curr_cap = ncap;
 }
 return 0;
}

static void free_temp_shapes(struct scene_cmd *cmds, size_t n) {
 for (size_t i = 0; i < n; i++) {
  free(cmds[i].temp_glyphs);
  cmds[i].temp_glyphs = NULL;
 }
}

static void clear_rect_black(struct fmtv_raster *r, int dx0, int dy0, int dx1, int dy1) {
 int cnt = dx1 - dx0;
 for (int py = dy0; py < dy1; py++) {
  uint32_t *dst = r->pixels + (size_t)py * WIDTH + (size_t)dx0;
  for (int k = 0; k < cnt; k++) dst[k] = 0xff000000u;
 }
}

#ifdef ALVIDAA_FMTV_GL
static int gl_load_fra1_cb(void *ctx, const char *name, int is_photo,
                           const struct fmtv_gl_photo_sig *psig,
                           uint32_t *sw_out, uint32_t *sh_out,
                           int *opaque_out, uint32_t **pixels_out) {
 struct fmtv_raster *r = (struct fmtv_raster *)ctx;
 *sw_out = 0;
 *sh_out = 0;
 *opaque_out = 0;
 *pixels_out = NULL;
 if (is_photo && (!psig || !psig->valid)) return 0;

 size_t len;
 unsigned char *bytes = load(is_photo ? r->images : r->dir, name,
                             12u + (size_t)WIDTH * HEIGHT * 4u, &len);
 if (!bytes) return 0;
 if (len < 12 || memcmp(bytes, "FRA1", 4)) {
  free(bytes);
  return -1;
 }
 uint32_t sw = word(bytes + 4), sh = word(bytes + 8);
 if (!sw || !sh || sw > WIDTH || sh > HEIGHT || len != 12u + (size_t)sw * sh * 4u) {
  free(bytes);
  return -1;
 }
 size_t count = (size_t)sw * (size_t)sh;
 uint32_t *pixels = malloc(count * sizeof(uint32_t));
 if (!pixels) {
  free(bytes);
  return -1;
 }
 int opaque = 1;
 const unsigned char *src = bytes + 12;
 for (size_t i = 0; i < count; i++) {
  uint32_t px = word(src + i * 4);
  pixels[i] = px;
  if ((px >> 24) != 255) opaque = 0;
 }
 free(bytes);
 *sw_out = sw;
 *sh_out = sh;
 *opaque_out = opaque;
 *pixels_out = pixels;
 return 1;
}

static int gl_render_glyph_cb(void *ctx, uint8_t font, uint32_t size,
                              uint32_t weight, uint32_t glyph_id,
                              int16_t *left_out, int16_t *top_out,
                              uint16_t *width_out, uint16_t *rows_out,
                              uint8_t **alpha_out) {
 struct fmtv_raster *r = (struct fmtv_raster *)ctx;
 *left_out = 0;
 *top_out = 0;
 *width_out = 0;
 *rows_out = 0;
 *alpha_out = NULL;
 if (ensure_face_state(r, font, size, weight) < 0) return -1;
 FT_Face face = r->fonts[font];
 if (FT_Load_Glyph(face, glyph_id, FT_LOAD_DEFAULT) ||
     FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) return -1;
 FT_GlyphSlot glyph = face->glyph;
 FT_Bitmap *bitmap = &glyph->bitmap;
 if (bitmap->pixel_mode != FT_PIXEL_MODE_GRAY && bitmap->rows) return -1;

 size_t pbytes = (size_t)bitmap->width * (size_t)bitmap->rows;
 uint8_t *alpha = NULL;
 if (pbytes) {
  alpha = malloc(pbytes);
  if (!alpha) return -1;
  for (unsigned row = 0; row < bitmap->rows; row++) {
   memcpy(alpha + (size_t)row * bitmap->width,
          bitmap->buffer + (ptrdiff_t)row * bitmap->pitch,
          bitmap->width);
  }
 }
 *left_out = (int16_t)glyph->bitmap_left;
 *top_out = (int16_t)glyph->bitmap_top;
 *width_out = (uint16_t)bitmap->width;
 *rows_out = (uint16_t)bitmap->rows;
 *alpha_out = alpha;
 return 0;
}

static void to_gl_psig(const struct photo_sig *src, struct fmtv_gl_photo_sig *dst) {
 memset(dst, 0, sizeof *dst);
 dst->images_gen = src->images_gen;
 dst->valid = src->valid;
 if (src->valid) {
  dst->dev = (uint64_t)src->dev;
  dst->ino = (uint64_t)src->ino;
  dst->size = (int64_t)src->size;
  dst->mtime_sec = (int64_t)src->mtime_sec;
  dst->mtime_nsec = src->mtime_nsec;
  dst->ctime_sec = (int64_t)src->ctime_sec;
  dst->ctime_nsec = src->ctime_nsec;
 }
}

static int draw_scene_gl(struct fmtv_raster *r, const struct dirty_list *dl, size_t curr_n) {
 if (r->window) {
  if (fmtv_gl_attach_window(r->gl, r->window) < 0) return -2;
  struct fmtv_gl_window_info wi;
  if (!g_direct_reported && fmtv_gl_window_info(r->gl, &wi)) {
   char swap[16];
   if (wi.swap_behavior == 0x3094) snprintf(swap, sizeof swap, "preserved");
   else if (wi.swap_behavior == 0x3095) snprintf(swap, sizeof swap, "destroyed");
   else snprintf(swap, sizeof swap, "0x%x", (unsigned)wi.swap_behavior);
   fprintf(stderr, "fmtv-raster: direct config=0x%x rgba=%d/%d/%d/%d surface_type=0x%x swap=%s buffer_age=%s "
           "redraw=partial-fbo composite=full\n", (unsigned)wi.config_id, wi.red, wi.green, wi.blue, wi.alpha,
           (unsigned)wi.surface_type, swap, wi.buffer_age_ext ? "ext" : "none");
   g_direct_reported = 1;
  }
 }
 int rc = fmtv_gl_begin_frame(r->gl, dl->full);
 if (rc < 0) return rc;
#ifdef FMTV_RASTER_TEST
 if (r->gl_fail_next) {
  r->gl_fail_next = 0;
  fmtv_gl_test_arm_fail(r->gl);
 }
#endif

 for (int k = 0; k < dl->count; k++) {
  int dx0 = dl->rects[k].x0, dy0 = dl->rects[k].y0, dx1 = dl->rects[k].x1, dy1 = dl->rects[k].y1;
  size_t start_idx = 0;
  int need_clear = dl->full ? 0 : 1;

  for (size_t s = 0; s < curr_n; s++) {
   const struct scene_cmd *cmd = &r->curr_cmds[s];
   int covers = ((int)cmd->x <= dx0 && (int)(cmd->x + cmd->w) >= dx1 &&
                 (int)cmd->y <= dy0 && (int)(cmd->y + cmd->h) >= dy1);
   if (cmd->op == 1 || cmd->op == 8) {
    if (covers && cmd->style == 0 && (cmd->c >> 24) == 255) {
     uint32_t bottom = (cmd->op == 8) ? word(r->curr_bytes + cmd->offset + 32) : cmd->c;
     if ((bottom >> 24) == 255) {
      start_idx = s;
      need_clear = 0;
     }
    }
    continue;
   }
   break;
  }

  rc = fmtv_gl_begin_rect(r->gl, dx0, dy0, dx1, dy1, need_clear);
  if (rc < 0) return rc;

  for (size_t s = start_idx; s < curr_n; s++) {
   const struct scene_cmd *cmd = &r->curr_cmds[s];
   if ((int)cmd->x >= dx1 || (int)(cmd->x + cmd->w) <= dx0 ||
       (int)cmd->y >= dy1 || (int)(cmd->y + cmd->h) <= dy0) continue;
   const unsigned char *payload = r->curr_bytes + cmd->offset + 32;
   if (cmd->op == 1 || cmd->op == 8) {
    uint32_t bottom = (cmd->op == 8) ? word(payload) : cmd->c;
    rc = fmtv_gl_draw_rect(r->gl, (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                           cmd->c, (int)cmd->style, bottom);
    if (rc < 0) return rc;
   } else if (cmd->op == 2 || cmd->op == 6 || cmd->op == 7) {
    unsigned weight = (cmd->style >> 16) ? (cmd->style >> 16) : 400;
    unsigned size = cmd->style & 65535;
    struct shape_entry fb_shape;
    fb_shape.glyphs = NULL;
    const struct shaped_glyph *glyphs = cmd->temp_glyphs;
    uint32_t gcount = cmd->temp_count;
    int gextent = cmd->temp_extent;
    if (!glyphs && cmd->n > 0) {
     const struct shape_entry *se = get_shape(r, payload, cmd->n, size, weight, cmd->lang, &fb_shape);
     if (!se) return -1;
     glyphs = se->glyphs;
     gcount = se->count;
     gextent = se->extent;
    }
    if (gcount > 0) {
     struct fmtv_gl_shaped_glyph sbuf[128];
     struct fmtv_gl_shaped_glyph *gbuf = sbuf;
     if (gcount > 128u) {
      gbuf = malloc((size_t)gcount * sizeof *gbuf);
      if (!gbuf) {
       free(fb_shape.glyphs);
       return -1;
      }
     }
     for (uint32_t gi = 0; gi < gcount; gi++) {
      gbuf[gi].font = glyphs[gi].font;
      gbuf[gi].glyph_id = glyphs[gi].glyph_id;
      gbuf[gi].rel_pen = glyphs[gi].rel_pen;
      gbuf[gi].rel_baseline = glyphs[gi].rel_baseline;
      gbuf[gi].x_off = glyphs[gi].x_off;
      gbuf[gi].y_off = glyphs[gi].y_off;
     }
     rc = fmtv_gl_draw_text(r->gl, gbuf, gcount, gextent,
                            (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                            cmd->c, size, weight, cmd->op >= 6, cmd->op == 7,
                            dx0, dy0, dx1, dy1);
     if (gbuf != sbuf) free(gbuf);
    }
    free(fb_shape.glyphs);
    if (rc < 0) return rc;
   } else if (cmd->op == 3 || cmd->op == 5) {
    if (!asset_key(payload, cmd->n)) return -1;
    char name[90];
    memcpy(name, payload, cmd->n);
    memcpy(name + cmd->n, ".rgba", 6);
    struct fmtv_gl_photo_sig gsig;
    if (cmd->is_photo) to_gl_psig(&cmd->psig, &gsig);
    rc = fmtv_gl_draw_image(r->gl, name, cmd->is_photo,
                            cmd->is_photo ? &gsig : NULL,
                            (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                            cmd->c, cmd->style, cmd->op == 5);
    if (rc < 0) return rc;
   }
  }
 }

 struct fmtv_gl_rect grects[MAX_DIRTY_RECTS];
 for (int k = 0; k < dl->count; k++) {
  grects[k] = (struct fmtv_gl_rect){dl->rects[k].x0, dl->rects[k].y0, dl->rects[k].x1, dl->rects[k].y1};
 }
 return fmtv_gl_end_frame(r->gl, grects, dl->count, dl->full, r->window ? NULL : r->pixels);
}
#endif

static int raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length);

/* Timed frames are those that repainted pixels; revision-only (no-change) frames and rejected frames are not counted. */
int fmtv_raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length) {
 if (!r) return -1;
 r->drew = r->drew_gpu = 0;
 uint64_t t0 = now_ns();
 int rc = raster_draw(r, data, length);
 if (rc == 0 && r->drew) {
  uint64_t dt = now_ns() - t0;
  if (!r->frames) r->first_ns = dt;
  r->frames++;
  r->gpu_frames += (unsigned)r->drew_gpu;
  r->sum_ns += dt;
  if (dt > r->max_ns) r->max_ns = dt;
  /* The UI may leave via _exit without closing the raster; keep the summary flowing. */
  if (r->frames % 64 == 0) timing_report(r);
 }
 return rc;
}

static int raster_draw(struct fmtv_raster *r, const unsigned char *data, size_t length) {
 if (!r || !data || length < 16 || length > 131072 || memcmp(data, "FMTV2\0\0\0", 8)) return -1;
 uint32_t count = word(data + 8);
 if (count > 512) return -1;

 /* Validate every record before painting; no partially accepted protocol. */
 size_t at = 16;
 uint64_t work = 0;
 for (uint32_t i = 0; i < count; i++) {
  if (length - at < 32) return -1;
  const unsigned char *p = data + at;
  uint32_t op = word(p), x = word(p + 4), y = word(p + 8), w = word(p + 12), h = word(p + 16),
           style = word(p + 24), n = word(p + 28),
           size = (op == 2 || op == 6 || op == 7) ? style & 65535 : style, weight = style >> 16;
  if (op < 1 || op > 8 || x >= WIDTH || y >= HEIGHT || !w || !h || w > WIDTH - x || h > HEIGHT - y ||
      n > 2048 || n > length - at - 32) return -1;
  if ((op == 1 && (n || size > 100)) ||
      ((op == 2 || op == 6 || op == 7) && (size < 10 || size > 240 || (weight && (weight < 100 || weight > 900)))) ||
      (op == 3 && (!asset_key(p + 32, n) || (size & 255) > 100 || (size >> 8) > 1))) return -1;
  if (op == 5 && (!asset_key(p + 32, n) || n < 7 || memcmp(p + 32, "photo_", 6) ||
                  word(p + 20) > 255 || (style & 65535) != 256 ||
                  ((style >> 16) & 255) > 80 || (style >> 24) > 100)) return -1;
  if (op == 4) {
   if (!n || n > 32) return -1;
   for (uint32_t j = 0; j < n; j++) {
    unsigned char ch = p[32 + j];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '-')) return -1;
   }
  }
  if (op == 8 && (n != 4 || size > 100)) return -1;
  if ((op == 6 || op == 7) && memchr(p + 32, '\n', n)) return -1;
  if (op == 2 || op == 6 || op == 7) {
   size_t t = 0;
   while (t < n) {
    size_t used;
    unsigned cp = utf8(p + 32 + t, n - t, &used);
    if (!used || !cp) return -1;
    t += used;
   }
  }
  work += (uint64_t)w * h * ((op == 3 || op == 5) ? 4 : 1);
  if (op == 2 || op == 6 || op == 7) work += (uint64_t)n * size * size;
  if (work > 40000000) return -1;
  at += 32 + n;
 }
 if (at != length) return -1;

 if (ensure_draw_buffers(r, count, length) < 0) return -1;
 memcpy(r->curr_bytes, data, length);

 /* Parse draw commands, tracking running language and pre-statting photo_* files. */
 char lang[33];
 memcpy(lang, r->language, sizeof lang);
 size_t curr_n = 0;
 at = 16;
 for (uint32_t i = 0; i < count; i++) {
  const unsigned char *p = r->curr_bytes + at;
  uint32_t op = word(p), n = word(p + 28);
  if (op == 4) {
   memcpy(lang, p + 32, n);
   lang[n] = 0;
   at += 32 + n;
   continue;
  }
  struct scene_cmd *cmd = &r->curr_cmds[curr_n++];
  memset(cmd, 0, sizeof *cmd);
  cmd->op = op;
  cmd->x = word(p + 4);
  cmd->y = word(p + 8);
  cmd->w = word(p + 12);
  cmd->h = word(p + 16);
  cmd->c = word(p + 20);
  cmd->style = word(p + 24);
  cmd->n = n;
  cmd->offset = at;
  cmd->matched_prev = -1;
  uint64_t h = fnv1a_add(fnv1a_init(), p, (size_t)32 + n);
  if (op == 2 || op == 6 || op == 7) {
   memcpy(cmd->lang, lang, sizeof cmd->lang);
   h = fnv1a_add(h, cmd->lang, strlen(cmd->lang) + 1);
  } else if ((op == 3 || op == 5) && n >= 6 && memcmp(p + 32, "photo_", 6) == 0) {
   char name[90];
   memcpy(name, p + 32, n);
   memcpy(name + n, ".rgba", 6);
   cmd->is_photo = 1;
   stat_photo(r->images, r->images_gen, name, &cmd->psig);
   h = fnv1a_psig(h, &cmd->psig);
  }
  cmd->hash = h;
  at += 32 + n;
 }

 /* Order-preserving scene diff against previous frame. */
 struct dirty_list dl;
 memset(&dl, 0, sizeof dl);
 if (!r->has_prev) {
  dl.full = 1;
  dl.count = 1;
  dl.rects[0] = (struct rect){0, 0, WIDTH, HEIGHT};
 } else {
  size_t p = 0;
  while (p < r->prev_n && p < curr_n &&
         cmds_equal(r->prev_bytes, &r->prev_cmds[p], r->curr_bytes, &r->curr_cmds[p])) {
   r->curr_cmds[p].matched_prev = (int32_t)p;
   p++;
  }
  size_t pe = r->prev_n, ce = curr_n;
  while (pe > p && ce > p &&
         cmds_equal(r->prev_bytes, &r->prev_cmds[pe - 1], r->curr_bytes, &r->curr_cmds[ce - 1])) {
   r->curr_cmds[ce - 1].matched_prev = (int32_t)(pe - 1);
   pe--;
   ce--;
  }
  size_t i = p, j = p;
  while (i < pe && j < ce) {
   if (cmds_equal(r->prev_bytes, &r->prev_cmds[i], r->curr_bytes, &r->curr_cmds[j])) {
    r->curr_cmds[j].matched_prev = (int32_t)i;
    i++;
    j++;
    continue;
   }
   size_t d_prev = 0, d_curr = 0;
   for (size_t d = 1; d <= DIFF_LOOKAHEAD; d++) {
    if (i + d < pe && cmds_equal(r->prev_bytes, &r->prev_cmds[i + d], r->curr_bytes, &r->curr_cmds[j])) {
     d_prev = d;
     break;
    }
    if (j + d < ce && cmds_equal(r->prev_bytes, &r->prev_cmds[i], r->curr_bytes, &r->curr_cmds[j + d])) {
     d_curr = d;
     break;
    }
   }
   if (d_prev) {
    for (size_t k = 0; k < d_prev; k++) dirty_add_cmd(&dl, &r->prev_cmds[i + k]);
    i += d_prev;
   } else if (d_curr) {
    for (size_t k = 0; k < d_curr; k++) dirty_add_cmd(&dl, &r->curr_cmds[j + k]);
    j += d_curr;
   } else {
    dirty_add_cmd(&dl, &r->prev_cmds[i]);
    dirty_add_cmd(&dl, &r->curr_cmds[j]);
    i++;
    j++;
   }
  }
  while (i < pe) { dirty_add_cmd(&dl, &r->prev_cmds[i]); i++; }
  while (j < ce) { dirty_add_cmd(&dl, &r->curr_cmds[j]); j++; }
 }

 uint64_t dirty_area = 0;
 if (dl.count > 0) {
  for (int k = 0; k < dl.count; k++) {
   dirty_area += (uint64_t)(dl.rects[k].x1 - dl.rects[k].x0) *
                 (uint64_t)(dl.rects[k].y1 - dl.rects[k].y0);
  }
  if (!dl.full && dirty_area > (uint64_t)WIDTH * HEIGHT / 2) {
   dl.full = 1;
   dl.count = 1;
   dl.rects[0] = (struct rect){0, 0, WIDTH, HEIGHT};
   dirty_area = (uint64_t)WIDTH * HEIGHT;
  }
 }
 r->last_dirty_count = (unsigned)dl.count;
 r->last_dirty_area = dirty_area;

 /* Exact missingGlyphs accounting across ALL text commands in curr_cmds. */
 unsigned total_missing = 0;
 for (size_t i = 0; i < curr_n; i++) {
  struct scene_cmd *cmd = &r->curr_cmds[i];
  if (cmd->op != 2 && cmd->op != 6 && cmd->op != 7) continue;
  if (cmd->matched_prev >= 0) {
   cmd->missing = r->prev_cmds[cmd->matched_prev].missing;
   total_missing += cmd->missing;
   continue;
  }
  unsigned weight = (cmd->style >> 16) ? (cmd->style >> 16) : 400;
  unsigned size = cmd->style & 65535;
  const unsigned char *txt = r->curr_bytes + cmd->offset + 32;
  if (cmd->n <= 256) {
   struct shape_entry fb_shape;
   fb_shape.glyphs = NULL;
   const struct shape_entry *se = get_shape(r, txt, cmd->n, size, weight, cmd->lang, &fb_shape);
   if (!se) { free_temp_shapes(r->curr_cmds, curr_n); return -1; }
   cmd->missing = se->missing;
   if (cmd->op >= 6 && se->extent < 0) {
    free(fb_shape.glyphs);
    free_temp_shapes(r->curr_cmds, curr_n);
    return -1;
   }
   free(fb_shape.glyphs);
  } else {
   if (shape_run(r, txt, cmd->n, size, weight, cmd->lang,
                 &cmd->temp_glyphs, &cmd->temp_count, &cmd->temp_extent, &cmd->missing) < 0) {
    free_temp_shapes(r->curr_cmds, curr_n);
    return -1;
   }
   if (cmd->op >= 6 && cmd->temp_extent < 0) {
    free_temp_shapes(r->curr_cmds, curr_n);
    return -1;
   }
  }
  total_missing += cmd->missing;
 }

 /* Revision-only / identical scene: skip all pixel writes. */
 if (dl.count == 0) {
  free_temp_shapes(r->curr_cmds, curr_n);
  r->revision = word(data + 12);
  memcpy(r->language, lang, sizeof r->language);
  r->missing = total_missing;
  return 0;
 }

 /* Invalidate previous snapshot BEFORE mutating r->pixels. */
 r->has_prev = 0;
 r->drew = 1;

#ifdef ALVIDAA_FMTV_GL
 r->on_window = 0;
 if (r->gl && !r->gl_disabled) {
  uint64_t scene_t0 = now_ns();
  int gl_rc = draw_scene_gl(r, &dl, curr_n);
  uint64_t scene_dt = now_ns() - scene_t0;
  if (gl_rc == -1) {
   free_temp_shapes(r->curr_cmds, curr_n);
   return -1;
  }
  if (gl_rc == 0 && r->window) {
   uint64_t t0 = now_ns();
   gl_rc = fmtv_gl_present(r->gl);
   uint64_t dt = now_ns() - t0;
   if (gl_rc == 0) {
    struct fmtv_gl_window_info wi;
    r->buffer_age = fmtv_gl_window_info(r->gl, &wi) ? wi.buffer_age : -1;
    r->on_window = 1;
    r->direct_frames++;
    r->present_sum_ns += dt;
    r->scene_sum_ns += scene_dt;
    if (dt > r->present_max_ns) r->present_max_ns = dt;
   }
  }
  if (gl_rc == 0) {
   gpu_report(r, 1);
   r->drew_gpu = 1;
   goto draw_done;
  }
  gl_fall_back(r);
  dl.full = 1;
  dl.count = 1;
  dl.rects[0] = (struct rect){0, 0, WIDTH, HEIGHT};
 } else {
  gpu_report(r, 0);
 }
#else
 gpu_report(r, 0);
#endif

 for (int k = 0; k < dl.count; k++) {
  int dx0 = dl.rects[k].x0, dy0 = dl.rects[k].y0, dx1 = dl.rects[k].x1, dy1 = dl.rects[k].y1;
  size_t start_idx = 0;
  int need_clear = 1;

  /* Opaque-cover start-index skip (only skipping earlier op==1/8). */
  for (size_t s = 0; s < curr_n; s++) {
   const struct scene_cmd *cmd = &r->curr_cmds[s];
   int covers = ((int)cmd->x <= dx0 && (int)(cmd->x + cmd->w) >= dx1 &&
                 (int)cmd->y <= dy0 && (int)(cmd->y + cmd->h) >= dy1);
   if (cmd->op == 1 || cmd->op == 8) {
    if (covers && cmd->style == 0 && (cmd->c >> 24) == 255) {
     uint32_t bottom = (cmd->op == 8) ? word(r->curr_bytes + cmd->offset + 32) : cmd->c;
     if ((bottom >> 24) == 255) {
      start_idx = s;
      need_clear = 0;
     }
    }
    continue;
   }
   if (cmd->op == 3 && covers && !cmd->style && !cmd->c) {
    char name[90];
    memcpy(name, r->curr_bytes + cmd->offset + 32, cmd->n);
    memcpy(name + cmd->n, ".rgba", 6);
    struct raw_entry fb_raw;
    fb_raw.pixels = NULL;
    int raw_err = 0;
    const struct raw_entry *raw = get_raw_image(r, name, cmd->is_photo, &cmd->psig, &fb_raw, &raw_err);
    if (raw_err < 0) {
     free(fb_raw.pixels);
     free_temp_shapes(r->curr_cmds, curr_n);
     return -1;
    }
    if (raw && raw->sw == cmd->w && raw->sh == cmd->h && raw->opaque) {
     start_idx = s;
     need_clear = 0;
    }
    free(fb_raw.pixels);
   }
   break;
  }

  if (need_clear) clear_rect_black(r, dx0, dy0, dx1, dy1);

  for (size_t s = start_idx; s < curr_n; s++) {
   const struct scene_cmd *cmd = &r->curr_cmds[s];
   if ((int)cmd->x >= dx1 || (int)(cmd->x + cmd->w) <= dx0 ||
       (int)cmd->y >= dy1 || (int)(cmd->y + cmd->h) <= dy0) continue;
   const unsigned char *payload = r->curr_bytes + cmd->offset + 32;
   if (cmd->op == 1 || cmd->op == 8) {
    uint32_t bottom = (cmd->op == 8) ? word(payload) : cmd->c;
    rectangle_clipped(r, (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                      cmd->c, (int)cmd->style, bottom, dx0, dy0, dx1, dy1);
   } else if (cmd->op == 2 || cmd->op == 6 || cmd->op == 7) {
    unsigned weight = (cmd->style >> 16) ? (cmd->style >> 16) : 400;
    unsigned size = cmd->style & 65535;
    if (text_clipped(r, payload, cmd->n, (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                     cmd->c, size, weight, cmd->lang, cmd->op >= 6, cmd->op == 7,
                     cmd->temp_glyphs, cmd->temp_count, cmd->temp_extent,
                     dx0, dy0, dx1, dy1) < 0) {
     free_temp_shapes(r->curr_cmds, curr_n);
     return -1;
    }
   } else if (cmd->op == 3 || cmd->op == 5) {
    if (picture_clipped(r, payload, cmd->n, (int)cmd->x, (int)cmd->y, (int)cmd->w, (int)cmd->h,
                        cmd->c, cmd->style, cmd->op == 5, cmd->is_photo ? &cmd->psig : NULL,
                        dx0, dy0, dx1, dy1) < 0) {
     free_temp_shapes(r->curr_cmds, curr_n);
     return -1;
    }
   }
  }
 }

#ifdef ALVIDAA_FMTV_GL
draw_done:
#endif
 free_temp_shapes(r->curr_cmds, curr_n);
 r->revision = word(data + 12);
 memcpy(r->language, lang, sizeof r->language);
 r->missing = total_missing;

 struct scene_cmd *tmp_c = r->prev_cmds;
 r->prev_cmds = r->curr_cmds;
 r->curr_cmds = tmp_c;
 size_t tmp_cap = r->prev_cap;
 r->prev_cap = r->curr_cap;
 r->curr_cap = tmp_cap;
 r->prev_n = curr_n;

 unsigned char *tmp_b = r->prev_bytes;
 r->prev_bytes = r->curr_bytes;
 r->curr_bytes = tmp_b;
 size_t tmp_bcap = r->prev_bytes_cap;
 r->prev_bytes_cap = r->curr_bytes_cap;
 r->curr_bytes_cap = tmp_bcap;
 r->prev_bytes_len = length;

 r->has_prev = 1;
 return 0;
}
