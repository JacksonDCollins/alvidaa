/* SPDX-License-Identifier: GPL-2.0-or-later
 * Uses the real host DirectFB resource fake and real window.c teardown. */
#define main emulator_unused_main
#include "../emulator/display.c"
#undef main
#include <assert.h>
static int requested,tries,polls,draws,mode,waits,inputs;
static int pending_event,event_prefix,events_seen,forced_calls,destroy_calls,destroyed_seen;
static int inject_wait,inject_on_settle,event_error,forced_decision=1;
static int late_type;
static DFBResult late_event(IDirectFBEventBuffer* p,DFBEvent* e){
 (void)p;if(!pending_event)return DFB_BUFFEREMPTY;
 if(event_prefix){--event_prefix;memset(e,0,sizeof *e);e->clazz=DFEC_WINDOW;e->window.type=DWET_KEYDOWN;e->window.key_symbol=DIKS_ENTER;return DFB_OK;}
 pending_event=0;++events_seen;if(event_error)return DFB_FAILURE;
 memset(e,0,sizeof *e);e->clazz=DFEC_WINDOW;e->window.type=late_type;
 if(late_type==DWET_DESTROYED)destroyed_seen=1;
 return DFB_OK;
}
static DFBResult checked_destroy(IDirectFBWindow* p){(void)p;assert(!destroyed_seen);++destroy_calls;return DFB_OK;}
static DFBResult checked_opacity(IDirectFBWindow* p,u8 v){(void)p;if(!v)assert(!destroyed_seen);return DFB_OK;}
static uint64_t test_now(void){return 100+(uint64_t)waits*20;}
static int test_cancelled(void){return requested;}
static int test_input(enum launcher_key* key,int* down){(void)key;(void)down;++inputs;requested=1;return 0;}
static DFBResult test_draw(IDirectFBSurface* s,int w,int h,void* p){(void)s;(void)w;(void)h;(void)p;++draws;return DFB_OK;}
static int test_poll(void* p){(void)p;++polls;assert(live[0]&&live[1]&&live[2]&&live[3]);assert(!cleanup);return 0;}
static int test_wait(unsigned ms){(void)ms;++waits;if(inject_wait&&waits==inject_wait)pending_event=1;return 0;}
static int test_prepare(void* p,int forced){
 (void)p;++tries;assert(!cleanup);assert(live[0]&&live[1]&&live[2]&&live[3]);
 if(forced){++forced_calls;return forced_decision;}
 if(mode==1&&tries==3)return -1; /* external ownership loss during refused close */
 if(inject_on_settle&&tries==4)pending_event=1;
 return tries>=4?1:0;
}
static void reset(void){
 memset(live,0,sizeof live);cleanup=fail_create=fail_release=0;requested=tries=polls=draws=waits=inputs=0;
 pending_event=event_prefix=events_seen=forced_calls=destroy_calls=destroyed_seen=0;
 inject_wait=inject_on_settle=event_error=0;forced_decision=1;late_type=DWET_LOSTFOCUS;
 root.GetDisplayLayer=get_layer;layer.CreateWindow=create;layer.Release=drop_layer;
 window.GetOpacity=get_opacity;window.SetOpacity=checked_opacity;window.GetSurface=get_surface;window.CreateEventBuffer=get_events;window.SetOptions=options;window.RequestFocus=window_ok;window.Destroy=checked_destroy;window.Release=drop_window;
 surface.GetSize=size;surface.GetPixelFormat=format;surface.Release=drop_surface;events.GetEvent=late_event;events.Release=drop_events;
}
int main(void){
 struct launcher_clock timing={test_now,test_cancelled,test_wait,NULL,released};
 struct launcher_presentation presentation={test_draw,test_poll,NULL,test_prepare,NULL,NULL};
 reset();assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_OK);
 assert(tries==4&&polls==4&&draws==1&&cleanup);for(int i=0;i<4;++i)assert(!live[i]);
 mode=1;reset();assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_FAILURE);
 assert(tries==3&&polls==3&&draws==1&&!cleanup);for(int i=0;i<4;++i)assert(!live[i]);
 mode=0;
 const int losses[]={DWET_LOSTFOCUS,DWET_CLOSE,DWET_DESTROYED};
 for(unsigned i=0;i<sizeof losses/sizeof losses[0];++i){
  reset();late_type=losses[i];inject_wait=2;
  assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_FAILURE);
  assert(events_seen==1&&forced_calls==1&&!cleanup&&draws==1&&inputs==1);
  assert(destroy_calls==(late_type==DWET_DESTROYED?0:1));
  for(int j=0;j<4;++j)assert(!live[j]);
 }
 /* A full event batch must not be mistaken for an empty lifecycle queue. */
 reset();inject_wait=2;event_prefix=200;
 assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_FAILURE);
 assert(events_seen==1&&forced_calls==1&&!cleanup&&draws==1&&inputs==1);
 /* Failed reads and forced refusal also suppress a clean-release receipt. */
 reset();inject_wait=2;event_error=1;forced_decision=0;
 assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_FAILURE);
 assert(events_seen==1&&forced_calls==1&&!cleanup);
 /* Catch loss queued by the last suspension attempt before releasing graphics. */
 reset();inject_on_settle=1;
 assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_FAILURE);
 assert(events_seen==1&&forced_calls==1&&!cleanup&&draws==1);
 reset();presentation.prepare_release=NULL;
 assert(launcher_run_owned_ui(&root,1,0,&timing,test_input,&presentation)==DFB_OK&&cleanup&&tries==0);
 puts("pre-teardown refusal retains all resources; polling settles; forced loss has no release receipt; legacy unchanged");return 0;
}
