/* SPDX-License-Identifier: MIT */
#ifndef FMTV_RASTER_H
#define FMTV_RASTER_H
#include <stddef.h>
#include <stdint.h>
struct fmtv_raster;
/* CPU rendering shared by the software emulator and DirectFB presentation.
 * assets is an already-owned directory. No URLs, scripts or device access. */
struct fmtv_raster *fmtv_raster_open(const char *assets);
struct fmtv_raster *fmtv_raster_open_fd(int assets);
int fmtv_raster_images(struct fmtv_raster *,int directory);
void fmtv_raster_close(struct fmtv_raster *);
int fmtv_raster_draw(struct fmtv_raster *, const unsigned char *, size_t);
/* Direct GPU presentation (GPU build and ALVIDAA_GPU=direct; otherwise a no-op). window is the
 * caller's IDirectFBSurface; later draws composite onto it and swap, on the calling thread.
 * The same window again is a no-op. Detach before that surface is released or destroyed. */
void fmtv_raster_attach_window(struct fmtv_raster *, void *window);
void fmtv_raster_detach_window(struct fmtv_raster *);
/* 1: the window already shows the last draw (swapped, or unchanged); pixels are stale, skip the
 * copy. 0: present pixels as usual (after any failure the raster redrew them in full on the CPU). */
int fmtv_raster_on_window(const struct fmtv_raster *);
/* The presenter reports the nanoseconds one CPU-frame lock+copy+flip took; summarised with the draw timing. */
void fmtv_raster_note_present(struct fmtv_raster *, uint64_t ns);
const uint32_t *fmtv_raster_pixels(const struct fmtv_raster *);
unsigned fmtv_raster_revision(const struct fmtv_raster *);
unsigned fmtv_raster_missing(const struct fmtv_raster *);
#endif
