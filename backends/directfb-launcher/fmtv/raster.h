/* SPDX-License-Identifier: MIT */
#ifndef FMTV_RASTER_H
#define FMTV_RASTER_H
#include <stddef.h>
#include <stdint.h>
struct fmtv_raster;
/* Scene renderer shared by the software emulator and DirectFB presentation. Built with
 * ALVIDAA_FMTV_GL it draws on the GPU unless ALVIDAA_GPU=0 asks for the CPU; there is no fallback,
 * and a GPU failure fails the draw. Built without it, it is the CPU renderer.
 * assets is an already-owned directory. No URLs, scripts or device access. */
struct fmtv_raster *fmtv_raster_open(const char *assets);
struct fmtv_raster *fmtv_raster_open_fd(int assets);
int fmtv_raster_images(struct fmtv_raster *,int directory);
void fmtv_raster_close(struct fmtv_raster *);
int fmtv_raster_draw(struct fmtv_raster *, const unsigned char *, size_t);
/* GPU renderer only (otherwise a no-op). window is the caller's IDirectFBSurface; later draws
 * render onto it and swap, on the calling thread, and fail while no window is attached.
 * The same window again is a no-op. Detach before that surface is released or destroyed. */
void fmtv_raster_attach_window(struct fmtv_raster *, void *window);
void fmtv_raster_detach_window(struct fmtv_raster *);
/* 1: the window already shows the last draw (swapped, or unchanged); pixels are unused, skip the
 * copy. 0: present pixels as usual (CPU renderer). */
int fmtv_raster_on_window(const struct fmtv_raster *);
/* The presenter reports the nanoseconds one CPU-frame lock+copy+flip took; summarised with the draw timing. */
void fmtv_raster_note_present(struct fmtv_raster *, uint64_t ns);
const uint32_t *fmtv_raster_pixels(const struct fmtv_raster *);
unsigned fmtv_raster_revision(const struct fmtv_raster *);
unsigned fmtv_raster_missing(const struct fmtv_raster *);
#endif
