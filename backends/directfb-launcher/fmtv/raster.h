/* SPDX-License-Identifier: GPL-2.0-or-later */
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
const uint32_t *fmtv_raster_pixels(const struct fmtv_raster *);
unsigned fmtv_raster_revision(const struct fmtv_raster *);
unsigned fmtv_raster_missing(const struct fmtv_raster *);
#endif
