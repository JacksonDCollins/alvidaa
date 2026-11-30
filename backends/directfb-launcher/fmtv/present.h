/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef FMTV_PRESENT_H
#define FMTV_PRESENT_H
#include "../launcher.h"
struct fmtv_present;
struct fmtv_present *fmtv_present_open(const char *assets,const char *scene);
struct fmtv_present *fmtv_present_open_at(int assets,int scenes);
const struct launcher_presentation *fmtv_present_ui(struct fmtv_present *);
void fmtv_present_changed(struct fmtv_present *);
unsigned fmtv_present_revision(struct fmtv_present *);
unsigned fmtv_present_missing(struct fmtv_present *);
void fmtv_present_close(struct fmtv_present *);
#endif
