/* SPDX-License-Identifier: MIT
 * Host-only software DirectFB adapter. Runs the real model/draw/window code.
 * No firmware libraries, device files, privilege changes or network calls.
 */
#include "../launcher.h"
#ifdef FMTV
#include "../fmtv/present.h"
static struct fmtv_present *ui;
#ifdef ALVIDAA_NATIVE_UI
#include "../alvidaa/c_api.h"
static struct alvidaa_ui *native_ui;
#endif
#endif
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static IDirectFB root;
static IDirectFBDisplayLayer layer;
static IDirectFBWindow window;
static IDirectFBSurface surface;
static IDirectFBEventBuffer events;
static struct launcher_model model;
static unsigned pixels[1920*1080], colour, frames;
static int live[4], cleanup, fail_release, fail_create, pending_selection, display_failed;
static volatile sig_atomic_t stopped,forced_stop;
static const char *image;
static void stop(int sig){(void)sig;forced_stop=1;stopped=1;}
#ifdef ALVIDAA_NATIVE_UI
static int valid_native_route(const char *id){
 if(!id||strncmp(id,"native_",7))return 0;
 size_t len=strlen(id+7);
 if(!len||len>32)return 0;
 for(size_t i=0;i<len;++i){
  char c=id[7+i];
  if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;
 }
 return 1;
}
static int native_action(void *context,int kind,const char *id,int physical){
 (void)context;
 if(!physical||!id||pending_selection||stopped)return 0;
 if(kind==5){
  if(!valid_native_route(id))return 0;
  printf("{\"event\":\"remove-native\",\"id\":\"%s\"}\n",id+7);fflush(stdout);return 1;
 }
 if(kind==6){
  if(!valid_native_route(id))return 0;
  printf("{\"event\":\"native-log\",\"id\":\"%s\"}\n",id+7);fflush(stdout);return 1;
 }
 if(kind!=0||(strcmp(id,"42")&&!valid_native_route(id)))return 0;
 if(!alvidaa_ui_suspend(native_ui))return 0;
 pending_selection=1;printf("{\"event\":\"select\",\"appId\":\"%s\"}\n",id);fflush(stdout);return 1;
}
static int native_prepare_release(void *context,int forced){
 (void)context;int settled=alvidaa_ui_suspend(native_ui);
 return forced||forced_stop?-1:settled?1:0;
}
#endif
static DFBResult get_layer(IDirectFB *p,DFBDisplayLayerID id,IDirectFBDisplayLayer **out){(void)p;if(id!=1)return DFB_INVARG;*out=&layer;++live[0];return DFB_OK;}
static DFBResult create(IDirectFBDisplayLayer *p,const DFBWindowDescription *d,IDirectFBWindow **out){(void)p;if(fail_create)return DFB_FAILURE;if(d->width!=1920||d->height!=1080||d->options!=DWOP_GHOST)return DFB_INVARG;*out=&window;++live[1];return DFB_OK;}
static DFBResult get_surface(IDirectFBWindow *p,IDirectFBSurface **out){(void)p;*out=&surface;++live[2];return DFB_OK;}
static DFBResult get_events(IDirectFBWindow *p,IDirectFBEventBuffer **out){(void)p;*out=&events;++live[3];return DFB_OK;}
#define RELEASE(name,type,n) static DFBResult name(type *p){(void)p;if(live[n]!=1)return DFB_FAILURE;--live[n];return fail_release?DFB_FAILURE:DFB_OK;}
RELEASE(drop_layer,IDirectFBDisplayLayer,0)
RELEASE(drop_window,IDirectFBWindow,1)
RELEASE(drop_surface,IDirectFBSurface,2)
RELEASE(drop_events,IDirectFBEventBuffer,3)
static DFBResult get_opacity(IDirectFBWindow *p,u8 *v){(void)p;*v=0;return DFB_OK;}
static DFBResult opacity(IDirectFBWindow *p,u8 v){(void)p;(void)v;return DFB_OK;}
static DFBResult options(IDirectFBWindow *p,DFBWindowOptions v){(void)p;(void)v;return DFB_OK;}
static DFBResult window_ok(IDirectFBWindow *p){(void)p;return DFB_OK;}
static DFBResult size(IDirectFBSurface *p,int *w,int *h){(void)p;*w=1920;*h=1080;return DFB_OK;}
static DFBResult format(IDirectFBSurface *p,DFBSurfacePixelFormat *f){(void)p;*f=DSPF_ARGB;return DFB_OK;}
static DFBResult flags(IDirectFBSurface *p,DFBSurfaceDrawingFlags f){(void)p;(void)f;return DFB_OK;}
static DFBResult set_colour(IDirectFBSurface *p,u8 r,u8 g,u8 b,u8 a){(void)p;(void)a;colour=(unsigned)r<<16|(unsigned)g<<8|b;return DFB_OK;}
static DFBResult clear(IDirectFBSurface *p,u8 r,u8 g,u8 b,u8 a){set_colour(p,r,g,b,a);for(unsigned i=0;i<1920*1080;++i)pixels[i]=colour;return DFB_OK;}
static DFBResult rectangle(IDirectFBSurface *p,int x,int y,int w,int h){(void)p;if(x<0||y<0||w<=0||h<=0||x+w>1920||y+h>1080)return DFB_INVARG;for(int row=y;row<y+h;++row)for(int col=x;col<x+w;++col)pixels[row*1920+col]=colour;return DFB_OK;}
static DFBResult rectangles(IDirectFBSurface *p,const DFBRectangle *r,unsigned n){for(unsigned i=0;i<n;++i){DFBResult v=rectangle(p,r[i].x,r[i].y,r[i].w,r[i].h);if(v!=DFB_OK)return v;}return DFB_OK;}
static DFBResult flip(IDirectFBSurface *p,const DFBRegion *r,DFBSurfaceFlipFlags f){(void)p;(void)r;(void)f;return DFB_OK;}
#ifdef FMTV
static DFBResult lock_surface(IDirectFBSurface *p,DFBSurfaceLockFlags flags,void **out,int *pitch){(void)p;if(flags!=DSLF_WRITE)return DFB_INVARG;*out=pixels;*pitch=1920*4;return DFB_OK;}
static DFBResult unlock_surface(IDirectFBSurface *p){(void)p;return DFB_OK;}
#endif
static DFBResult event(IDirectFBEventBuffer *p,DFBEvent *e){(void)p;(void)e;return DFB_BUFFEREMPTY;}
static void le32(unsigned char *p,unsigned v){for(unsigned i=0;i<4;++i)p[i]=(unsigned char)(v>>(8*i));}
static int snapshot(void){
 char temporary[4096];if(snprintf(temporary,sizeof temporary,"%s.tmp",image)>=(int)sizeof temporary)return -1;
 FILE *f=fopen(temporary,"wb");if(!f)return -1;
 unsigned char header[54]={0};header[0]='B';header[1]='M';le32(header+2,54+1920*1080*3);le32(header+10,54);le32(header+14,40);le32(header+18,1920);le32(header+22,1080);header[26]=1;header[28]=24;
 int ok=fwrite(header,1,54,f)==54;unsigned char row[1920*3];
 for(int y=1079;y>=0&&ok;--y){for(int x=0;x<1920;++x){unsigned c=pixels[y*1920+x];row[x*3]=(unsigned char)c;row[x*3+1]=(unsigned char)(c>>8);row[x*3+2]=(unsigned char)(c>>16);}ok=fwrite(row,1,sizeof row,f)==sizeof row;}
 if(fclose(f))ok=0;
 if(!ok||rename(temporary,image))return -1;
 return 0;
}
static uint64_t now(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
static int cancelled(void){return stopped;}
static int wait_time(unsigned ms){struct timespec t={ms/1000,(long)(ms%1000)*1000000};nanosleep(&t,NULL);return 0;}
static void presented(void){if(snapshot()){display_failed=1;stopped=1;return;}unsigned missing=0,revision=0;
#ifdef FMTV
 if(ui){missing=fmtv_present_missing(ui);revision=fmtv_present_revision(ui);}
#ifdef ALVIDAA_NATIVE_UI
 if(native_ui){missing=alvidaa_ui_missing(native_ui);revision=alvidaa_ui_revision(native_ui);}
#endif
#endif
 const char *state="null";
#ifdef ALVIDAA_NATIVE_UI
 if(native_ui)state=alvidaa_ui_status(native_ui);
#endif
 printf("{\"event\":\"frame\",\"number\":%u,\"selected\":%u,\"missingGlyphs\":%u,\"uiRevision\":%u,\"ui\":%s}\n",++frames,model.selected,missing,revision,state);fflush(stdout);}
static void released(void){cleanup=1;}
static int input(enum launcher_key *key,int *down){
 static char buffer[512];static size_t used;static int release=-1;
 if(release>=0){*key=(enum launcher_key)release;*down=0;release=-1;
#ifdef ALVIDAA_NATIVE_UI
  if(native_ui){alvidaa_ui_key(native_ui,(int)*key,0);return 0;}
#endif
  return 1;}
 char *newline=memchr(buffer,'\n',used);
 if(!newline){ssize_t n=read(0,buffer+used,sizeof buffer-used);if(n==0){stopped=1;return 0;}if(n<0){if(errno==EAGAIN||errno==EINTR)return 0;return -1;}used+=(size_t)n;newline=memchr(buffer,'\n',used);if(!newline)return used==sizeof buffer?-1:0;}
 size_t length=(size_t)(newline-buffer);char command[128];if(length>=sizeof command)return -1;memcpy(command,buffer,length);command[length]=0;memmove(buffer,newline+1,used-length-1);used-=length+1;
 if(!strcmp(command,"stop")||!strcmp(command,"handoff")){stopped=1;return 0;}
 if(pending_selection)return 0; /* Freeze selection while admission/teardown is pending. */
#ifdef FMTV
 if(ui){
  if(!strcmp(command,"redraw")){fmtv_present_changed(ui);return 0;}
  if(!strcmp(command,"app 42")){pending_selection=1;puts("{\"event\":\"select\",\"appId\":\"42\"}");fflush(stdout);return 0;}
  return -1;
 }
#endif
#ifdef ALVIDAA_NATIVE_UI
 if(native_ui&&!strncmp(command,"pointer ",8)){
  int x,y,activate;unsigned revision;char extra;
  if(sscanf(command+8,"%d %d %d %u %c",&x,&y,&activate,&revision,&extra)!=4||(activate!=0&&activate!=1))return -1;
  alvidaa_ui_pointer(native_ui,x,y,activate,revision);return 0;
 }
 if(native_ui&&!strncmp(command,"native-removed ",15)){
  char id[40],status[16],extra;
  if(sscanf(command+15,"%39s %15s %c",id,status,&extra)!=2)return -1;
  char msg[80];snprintf(msg,sizeof msg,"%s %s",!strcmp(status,"ok")?"Removed":"Failed to remove",id);
  alvidaa_ui_notify(native_ui,msg);return 0;
 }
 if(native_ui&&!strncmp(command,"native-log ",11)){
  char id[40],status[16],extra;
  if(sscanf(command+11,"%39s %15s %c",id,status,&extra)!=2)return -1;
  alvidaa_ui_native_log(native_ui,id,status);return 0;
 }
#endif
 const char *names[]={"up","down","left","right","select","back","home","0","1","2","3","4","5","6","7","8","9"};
 const char *name=NULL;int tap=0;
 if(!strncmp(command,"tap ",4)){name=command+4;*down=1;tap=1;}
 else if(!strncmp(command,"press ",6)){name=command+6;*down=1;}
 else if(!strncmp(command,"release ",8)){name=command+8;*down=0;}
 if(!name)return -1;
 for(unsigned i=0;i<sizeof names/sizeof *names;++i)if(!strcmp(name,names[i])){
  *key=(enum launcher_key)i;if(tap)release=(int)i;
#ifdef ALVIDAA_NATIVE_UI
  if(native_ui){alvidaa_ui_key(native_ui,(int)*key,*down);return 0;}
#endif
  if(i>=LAUNCH_KEY_COUNT)return -1;
  if(*key==LAUNCH_SELECT&&*down&&model.selected==0){if(!pending_selection){pending_selection=1;puts("{\"event\":\"select\",\"appId\":\"42\"}");fflush(stdout);}return 0;}
  return 1;
 }
 return -1;
}
int main(int argc,char **argv){
#ifdef FMTV
#ifdef ALVIDAA_NATIVE_UI
 if(argc!=8)return 125;
#else
 if(argc!=5&&argc!=7)return 125;
#endif
#else
 if(argc!=5)return 125;
#endif
 image=argv[1];char *end=NULL;unsigned long selected=strtoul(argv[2],&end,10);if(!end||*end||selected>=6)return 125;model.selected=(unsigned)selected;fail_create=!strcmp(argv[3],"create");fail_release=!strcmp(argv[3],"release");
 if(strcmp(argv[4],"HOST-EMULATOR-ONLY"))return 125;
 signal(SIGTERM,stop);signal(SIGINT,stop);int fdflags=fcntl(0,F_GETFL);if(fdflags<0||fcntl(0,F_SETFL,fdflags|O_NONBLOCK))return 125;
 root.GetDisplayLayer=get_layer;layer.CreateWindow=create;layer.Release=drop_layer;
 window.GetOpacity=get_opacity;window.SetOpacity=opacity;window.GetSurface=get_surface;window.CreateEventBuffer=get_events;window.SetOptions=options;window.RequestFocus=window_ok;window.Destroy=window_ok;window.Release=drop_window;
 surface.GetSize=size;surface.GetPixelFormat=format;surface.SetDrawingFlags=flags;surface.Clear=clear;surface.SetColor=set_colour;surface.FillRectangle=rectangle;surface.FillRectangles=rectangles;surface.Flip=flip;surface.Release=drop_surface;events.GetEvent=event;events.Release=drop_events;
 const struct launcher_clock timing={now,cancelled,wait_time,presented,released};
 DFBResult result;
#ifdef FMTV
 surface.Lock=lock_surface;surface.Unlock=unlock_surface;
#ifdef ALVIDAA_NATIVE_UI
 int view=open(argv[7],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(view<0)return 125;
 int assets=open(argv[5],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC),state=open(argv[6],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
 if(assets<0||state<0)return 125;
 native_ui=alvidaa_ui_open(assets,state,native_action,NULL);close(assets);close(state);
 if(!native_ui||!alvidaa_ui_restore_view(native_ui,view)){if(!alvidaa_ui_close(native_ui))return 126;native_ui=NULL;close(view);return 125;}
 struct launcher_presentation guarded=*alvidaa_ui_presentation(native_ui);
 guarded.prepare_release=native_prepare_release;
 result=launcher_run_owned_ui(&root,1,0,&timing,input,&guarded);
 if(result==DFB_OK&&!alvidaa_ui_save_view(native_ui,view))result=DFB_FAILURE;
 close(view);
 if(!alvidaa_ui_close(native_ui)){fputs("native settings close refused; forced process exit is not recovery\n",stderr);return 126;}
 native_ui=NULL;
#else
 if(argc==7){ui=fmtv_present_open(argv[5],argv[6]);if(!ui)return 125;}
 if(ui){result=launcher_run_owned_ui(&root,1,0,&timing,input,fmtv_present_ui(ui));fmtv_present_close(ui);ui=NULL;}
 else result=launcher_run_owned_model(&root,1,0,&timing,input,&model);
#endif /* ALVIDAA_NATIVE_UI */
#else
 result=launcher_run_owned_model(&root,1,0,&timing,input,&model);
#endif /* FMTV */
 if(display_failed)result=DFB_FAILURE;
 int remaining=live[0]+live[1]+live[2]+live[3];printf("{\"event\":\"done\",\"result\":%d,\"cleanup\":%s,\"liveResources\":%d,\"selected\":%u}\n",result,cleanup&&!remaining?"true":"false",remaining,model.selected);
 return result==DFB_OK&&cleanup&&!remaining?0:126;
}
