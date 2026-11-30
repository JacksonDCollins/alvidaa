/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "launcher.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static IDirectFB root;
static IDirectFBDisplayLayer layer;
static IDirectFBWindow window;
static IDirectFBSurface surface;
static IDirectFBEventBuffer events;
static int live[4], calls, fail_at, event_index, frames, focus_loss, cancel_now, bad_size, bad_opacity, release_confirmed;
static uint64_t ticks;
static unsigned colour, pixels[1920*1080];
static DFBResult step(void){return ++calls==fail_at?DFB_FAILURE:DFB_OK;}
static DFBResult layer_get(IDirectFB *p,DFBDisplayLayerID id,IDirectFBDisplayLayer **out){assert(p==&root&&id==1);DFBResult r=step();*out=r==DFB_OK?&layer:(void*)1;if(r==DFB_OK)live[0]++;return r;}
static DFBResult window_create(IDirectFBDisplayLayer *p,const DFBWindowDescription *d,IDirectFBWindow **out){assert(p==&layer&&d->options==DWOP_GHOST);DFBResult r=step();*out=r==DFB_OK?&window:(void*)1;if(r==DFB_OK)live[1]++;return r;}
static DFBResult surface_get(IDirectFBWindow *p,IDirectFBSurface **out){assert(p==&window);DFBResult r=step();*out=r==DFB_OK?&surface:(void*)1;if(r==DFB_OK)live[2]++;return r;}
static DFBResult events_get(IDirectFBWindow *p,IDirectFBEventBuffer **out){assert(p==&window);DFBResult r=step();*out=r==DFB_OK?&events:(void*)1;if(r==DFB_OK)live[3]++;return r;}
#define RELEASE(name,type,index) static DFBResult name(type *p){(void)p;assert(live[index]==1);--live[index];return step();}
RELEASE(layer_release,IDirectFBDisplayLayer,0)
RELEASE(window_release,IDirectFBWindow,1)
RELEASE(surface_release,IDirectFBSurface,2)
RELEASE(events_release,IDirectFBEventBuffer,3)
static DFBResult opacity_get(IDirectFBWindow *p,u8 *o){assert(p==&window);*o=bad_opacity?255:0;return step();}
static DFBResult opacity_set(IDirectFBWindow *p,u8 o){assert(p==&window);if(o)assert(frames==0&&live[3]);return step();}
static DFBResult options_set(IDirectFBWindow *p,DFBWindowOptions o){assert(p==&window&&o==DWOP_NONE&&live[3]);return step();}
static DFBResult focus(IDirectFBWindow *p){assert(p==&window);return step();}
static DFBResult destroy(IDirectFBWindow *p){assert(p==&window&&live[1]);return step();}
static DFBResult size(IDirectFBSurface *p,int *w,int *h){assert(p==&surface);*w=bad_size?1280:1920;*h=1080;return step();}
static DFBResult format(IDirectFBSurface *p,DFBSurfacePixelFormat *f){assert(p==&surface);*f=DSPF_ARGB;return step();}
static DFBResult flags(IDirectFBSurface *p,DFBSurfaceDrawingFlags f){assert(p==&surface&&f==DSDRAW_NOFX);return step();}
static DFBResult set_colour(IDirectFBSurface *p,u8 r,u8 g,u8 b,u8 a){assert(p==&surface&&a==255);colour=(unsigned)r<<16|(unsigned)g<<8|b;return step();}
static DFBResult clear(IDirectFBSurface *p,u8 r,u8 g,u8 b,u8 a){assert(p==&surface&&a==255);unsigned c=(unsigned)r<<16|(unsigned)g<<8|b;for(unsigned i=0;i<1920*1080;++i)pixels[i]=c;return step();}
static void paint(int x,int y,int w,int h){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=1920&&y+h<=1080);for(int row=y;row<y+h;++row)for(int col=x;col<x+w;++col)pixels[row*1920+col]=colour;}
static DFBResult rectangle(IDirectFBSurface *p,int x,int y,int w,int h){assert(p==&surface);paint(x,y,w,h);return step();}
static DFBResult rectangles(IDirectFBSurface *p,const DFBRectangle *r,unsigned count){assert(p==&surface&&count>0&&count<=256);for(unsigned i=0;i<count;++i)paint(r[i].x,r[i].y,r[i].w,r[i].h);return step();}
static DFBResult flip(IDirectFBSurface *p,const DFBRegion *r,DFBSurfaceFlipFlags f){assert(p==&surface&&!r&&f==DSFLIP_WAITFORSYNC);return step();}
static DFBResult event(IDirectFBEventBuffer *p,DFBEvent *e){assert(p==&events);DFBResult r=step();if(r!=DFB_OK)return r;if(event_index>=3)return DFB_BUFFEREMPTY;memset(e,0,sizeof(*e));e->clazz=DFEC_WINDOW;e->window.type=focus_loss?DWET_LOSTFOCUS:(event_index==2?DWET_KEYUP:DWET_KEYDOWN);e->window.key_symbol=DIKS_CURSOR_RIGHT;event_index++;return DFB_OK;}
static uint64_t now(void){return ticks;}
static int cancelled(void){return cancel_now;}
static int wait_time(unsigned ms){ticks+=ms;return 0;}
static int wait_unbounded(unsigned ms){(void)ms;ticks+=601000;if(ticks>=1202000)cancel_now=1;return 0;}
static void presented(void){++frames;}
static void released(void){release_confirmed=1;}
static int owned_count, owned_mode;
static int owned_input(enum launcher_key *key,int *down){
 ++owned_count;*key=LAUNCH_LEFT;*down=1;
 if(owned_mode==1)return 0;
 if(owned_mode==2)return -1;
 if(owned_mode==3){*down=2;return 1;}
 if(owned_mode==4)return 1;
 *key=LAUNCH_RIGHT;*down=owned_count<3;return owned_count<=3?1:0;
}
static void reset(void){memset(live,0,sizeof(live));calls=fail_at=event_index=frames=focus_loss=cancel_now=bad_size=bad_opacity=release_confirmed=0;ticks=0;}
static void closed(void){for(unsigned i=0;i<4;++i)assert(!live[i]);}
int main(int argc,char **argv){
 root.GetDisplayLayer=layer_get;layer.CreateWindow=window_create;layer.Release=layer_release;
 window.GetOpacity=opacity_get;window.SetOpacity=opacity_set;window.GetSurface=surface_get;window.CreateEventBuffer=events_get;window.SetOptions=options_set;window.RequestFocus=focus;window.Destroy=destroy;window.Release=window_release;
 surface.GetSize=size;surface.GetPixelFormat=format;surface.SetDrawingFlags=flags;surface.Clear=clear;surface.SetColor=set_colour;surface.FillRectangle=rectangle;surface.FillRectangles=rectangles;surface.Flip=flip;surface.Release=surface_release;events.GetEvent=event;events.Release=events_release;
 const struct launcher_clock timing={now,cancelled,wait_time,presented,released};
 reset();assert(launcher_run(&root,1,100,&timing)==DFB_OK);closed();assert(frames==2&&release_confirmed);int total=calls;
 if(argc==2){FILE *f=fopen(argv[1],"wb");assert(f);fprintf(f,"P6\n1920 1080\n255\n");for(unsigned i=0;i<1920*1080;++i){unsigned char p[]={pixels[i]>>16,pixels[i]>>8,pixels[i]};assert(fwrite(p,1,3,f)==3);}assert(!fclose(f));}
 for(int n=1;n<=total;++n){reset();fail_at=n;assert(launcher_run(&root,1,100,&timing)!=DFB_OK);closed();assert(release_confirmed==(n<=total-6));}
 reset();focus_loss=1;assert(launcher_run(&root,1,100,&timing)==DFB_OK);closed();assert(frames==1);
 reset();cancel_now=1;assert(launcher_run(&root,1,100,&timing)!=DFB_OK);assert(!calls);closed();
 reset();bad_size=1;assert(launcher_run(&root,1,100,&timing)!=DFB_OK);closed();assert(!frames);
 reset();bad_opacity=1;assert(launcher_run(&root,1,100,&timing)!=DFB_OK);closed();assert(!frames);
 reset();owned_count=owned_mode=0;assert(launcher_run_owned_input(&root,1,100,&timing,owned_input)==DFB_OK);closed();assert(frames==2&&release_confirmed);
 reset();owned_count=0;owned_mode=1;assert(launcher_run_owned_input(&root,1,100,&timing,owned_input)==DFB_OK);closed();assert(frames==1&&release_confirmed);
 for(int mode=2;mode<=3;++mode){reset();owned_count=0;owned_mode=mode;assert(launcher_run_owned_input(&root,1,100,&timing,owned_input)==DFB_FAILURE);closed();assert(release_confirmed);}
 reset();owned_count=0;owned_mode=4;assert(launcher_run_owned_input(&root,1,100,&timing,owned_input)==DFB_OK);closed();assert(owned_count==320&&release_confirmed);
 assert(launcher_run_owned_input(&root,1,100,&timing,NULL)==DFB_INVARG);
 struct launcher_model persistent={.selected=4};
 reset();owned_count=0;owned_mode=0;
 assert(launcher_run_owned_model(&root,1,100,&timing,owned_input,&persistent)==DFB_OK);closed();assert(persistent.selected==5);
 reset();owned_count=0;owned_mode=1;
 assert(launcher_run_owned_model(&root,1,100,&timing,owned_input,&persistent)==DFB_OK);closed();assert(persistent.selected==5);
 persistent.selected=6;assert(launcher_run_owned_model(&root,1,100,&timing,owned_input,&persistent)==DFB_INVARG);
 assert(launcher_run_owned_model(&root,1,100,&timing,owned_input,NULL)==DFB_INVARG);
 reset();const struct launcher_clock interactive={now,cancelled,wait_unbounded,presented,released};
 assert(launcher_run(&root,1,0,&interactive)==DFB_OK);closed();assert(ticks==1202000&&release_confirmed);
 assert(launcher_run(&root,1,600001,&timing)==DFB_INVARG);
 printf("Window lifecycle: %d injected failures, idle redraw suppression, cancellation, focus loss, size/opacity rejection passed\n",total);
 return 0;
}
