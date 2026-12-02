/* SPDX-License-Identifier: MIT */
#ifndef FMTV_RASTER_H
#define FMTV_RASTER_H
#include <stddef.h>
#include <stdint.h>
struct fmtv_raster;
/* GPU-only scene renderer (FreeType + HarfBuzz + GLES3 direct-to-window).
 * Every draw renders onto the attached native window and swaps; a GPU failure
 * fails the draw with no CPU fallback.
 * assets is an already-owned directory. No URLs, scripts or device access. */
struct fmtv_raster *fmtv_raster_open(const char *assets);
struct fmtv_raster *fmtv_raster_open_fd(int assets);
int fmtv_raster_images(struct fmtv_raster *, int directory);
void fmtv_raster_close(struct fmtv_raster *);
int fmtv_raster_draw(struct fmtv_raster *, const unsigned char *, size_t);
/* window is the caller's IDirectFBSurface; later draws render onto it and swap
 * on the calling thread, and fail while no window is attached.
 * The same window again is a no-op. Detach before that surface is released or destroyed. */
void fmtv_raster_attach_window(struct fmtv_raster *, void *window);
void fmtv_raster_detach_window(struct fmtv_raster *);
unsigned fmtv_raster_revision(const struct fmtv_raster *);
unsigned fmtv_raster_missing(const struct fmtv_raster *);
#if defined(FMTV_HOST_PBUFFER) || defined(FMTV_RASTER_TEST)
/* Host-only pbuffer rendering & readback (never compiled into the TV binary). */
void fmtv_raster_attach_pbuffer(struct fmtv_raster *);
const uint32_t *fmtv_raster_host_pixels(const struct fmtv_raster *);
#endif
#endif
