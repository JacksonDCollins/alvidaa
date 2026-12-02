/* SPDX-License-Identifier: MIT */
#include "present.h"
#include "raster.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
struct fmtv_present {struct fmtv_raster *raster;char *scene;int dir,changed;struct launcher_presentation ui;};
static int poll_scene(void *context){struct fmtv_present *p=context;int changed=p->changed;p->changed=0;return changed;}
static int release_scene(void *context,int forced){struct fmtv_present *p=context;if(p&&p->raster)fmtv_raster_detach_window(p->raster);return forced?-1:1;}
static DFBResult draw_scene(IDirectFBSurface *surface,int width,int height,void *context){
 struct fmtv_present *p=context;unsigned char bytes[131073];size_t used=0;
 if(!surface||width!=1920||height!=1080)return DFB_FAILURE;
 int fd=openat(p->dir,p->scene,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);if(fd<0)return DFB_FAILURE;
 struct stat st;int valid=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>=12&&st.st_size<=131072;
 while(valid&&used<sizeof bytes){ssize_t n=read(fd,bytes+used,sizeof bytes-used);if(n<0&&errno==EINTR)continue;if(n<0){valid=0;break;}if(!n)break;used+=(size_t)n;}
 close(fd);
 if(!valid||used!=(size_t)st.st_size)return DFB_FAILURE;
#ifdef FMTV_HOST_PBUFFER
 fmtv_raster_attach_pbuffer(p->raster);
 if(fmtv_raster_draw(p->raster,bytes,used))return DFB_FAILURE;
 const uint32_t *pixels=fmtv_raster_host_pixels(p->raster);
 if(!pixels)return DFB_FAILURE;
 void *memory=NULL;int pitch=0;DFBResult result=surface->Lock(surface,DSLF_WRITE,&memory,&pitch);if(result!=DFB_OK)return result;
 if(!memory||pitch<width*4||pitch>65536)result=DFB_FAILURE;
 else for(int y=0;y<height;y++)memcpy((unsigned char *)memory+(size_t)y*pitch,pixels+(size_t)y*width,(size_t)width*4);
 DFBResult unlocked=surface->Unlock(surface);if(result!=DFB_OK)return result;if(unlocked!=DFB_OK)return unlocked;
 return surface->Flip(surface,NULL,DSFLIP_WAITFORSYNC);
#else
 fmtv_raster_attach_window(p->raster,surface);
 return fmtv_raster_draw(p->raster,bytes,used)?DFB_FAILURE:DFB_OK;
#endif
}
struct fmtv_present *fmtv_present_open(const char *assets,const char *scene){
 if(!assets||!*assets||!scene||!*scene)return NULL;
 struct fmtv_present *p=calloc(1,sizeof *p);if(!p)return NULL;
 p->dir=AT_FDCWD;p->scene=strdup(scene);p->raster=fmtv_raster_open(assets);
 if(!p->scene||!p->raster){fmtv_present_close(p);return NULL;}
 char *directory=strdup(scene);if(!directory){fmtv_present_close(p);return NULL;}
 char *slash=strrchr(directory,'/');if(slash){if(slash==directory)slash[1]=0;else *slash=0;}else strcpy(directory,".");
 int images=open(directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);free(directory);
 int bad=images<0||fmtv_raster_images(p->raster,images);if(images>=0)close(images);
 if(bad){fmtv_present_close(p);return NULL;}
 p->ui.draw=draw_scene;p->ui.poll=poll_scene;p->ui.prepare_release=release_scene;p->ui.context=p;return p;
}
struct fmtv_present *fmtv_present_open_at(int assets,int scenes){
 struct stat st;if(fstat(scenes,&st)||!S_ISDIR(st.st_mode)||(st.st_mode&(S_IWGRP|S_IWOTH))||(st.st_uid!=0&&st.st_uid!=getuid()))return NULL;
 struct fmtv_present *p=calloc(1,sizeof *p);if(!p)return NULL;p->dir=-1;
 p->scene=strdup("fmtv.scene");p->dir=fcntl(scenes,F_DUPFD_CLOEXEC,11);p->raster=fmtv_raster_open_fd(assets);
 if(!p->scene||p->dir<0||!p->raster||fmtv_raster_images(p->raster,scenes)){fmtv_present_close(p);return NULL;}
 p->ui.draw=draw_scene;p->ui.poll=poll_scene;p->ui.prepare_release=release_scene;p->ui.context=p;return p;
}
const struct launcher_presentation *fmtv_present_ui(struct fmtv_present *p){return &p->ui;}
void fmtv_present_changed(struct fmtv_present *p){p->changed=1;}
unsigned fmtv_present_revision(struct fmtv_present *p){return fmtv_raster_revision(p->raster);}
unsigned fmtv_present_missing(struct fmtv_present *p){return fmtv_raster_missing(p->raster);}
void fmtv_present_close(struct fmtv_present *p){if(!p)return;fmtv_raster_close(p->raster);free(p->scene);if(p->dir>=0)close(p->dir);free(p);}
