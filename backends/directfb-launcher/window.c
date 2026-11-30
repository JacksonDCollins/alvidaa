/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "launcher.h"
#include <stddef.h>
static enum launcher_key translate(DFBInputDeviceKeySymbol symbol)
{
    switch(symbol) {
    case DIKS_CURSOR_UP: return LAUNCH_UP;
    case DIKS_CURSOR_DOWN: return LAUNCH_DOWN;
    case DIKS_CURSOR_LEFT: return LAUNCH_LEFT;
    case DIKS_CURSOR_RIGHT: return LAUNCH_RIGHT;
    case DIKS_ENTER: case DIKS_OK: case DIKS_SELECT: return LAUNCH_SELECT;
    case DIKS_HOME: return LAUNCH_HOME;
    case DIKS_BACK: case DIKS_ESCAPE: case DIKS_EXIT: case DIKS_BACKSPACE: return LAUNCH_BACK;
    default: return LAUNCH_KEY_COUNT;
    }
}
/* Drain lifecycle notifications during release without accepting gestures.
 * A full bounded batch is not proof that the queue is empty. */
static int release_events(IDirectFBEventBuffer *events,int *forced,int *destroyed)
{
    if(!events||*destroyed)return 1;
    for(unsigned count=0;count<64;++count){
        DFBEvent event;
        DFBResult result=events->GetEvent(events,&event);
        if(result==DFB_BUFFEREMPTY)return 1;
        if(result!=DFB_OK){*forced=1;return -1;}
        if(event.clazz!=DFEC_WINDOW)continue;
        if(event.window.type==DWET_LOSTFOCUS||event.window.type==DWET_CLOSE||event.window.type==DWET_DESTROYED){
            *forced=1;
            if(event.window.type==DWET_DESTROYED){*destroyed=1;return 1;}
        }
    }
    return 0;
}
#define TRY(call) do { result=(call); if(result!=DFB_OK)goto cleanup; } while(0)
#define RELEASE(call) do { DFBResult r=(call); if(r!=DFB_OK)clean=0; if(result==DFB_OK)result=r; } while(0)
static DFBResult run(IDirectFB *dfb, DFBDisplayLayerID id, unsigned duration, const struct launcher_clock *clock, launcher_input input, struct launcher_model *saved, const struct launcher_presentation *ui)
{
    IDirectFBDisplayLayer *layer=NULL;
    IDirectFBWindow *window=NULL;
    IDirectFBSurface *surface=NULL;
    IDirectFBEventBuffer *events=NULL;
    DFBResult result=DFB_OK;
    struct launcher_model local={0};
    struct launcher_model *model=saved?saved:&local;
    int destroyed=0,clean=1,forced=0,hidden=0;
    if(!dfb||!clock||!clock->now_ms||!clock->cancelled||!clock->wait_ms||duration>600000||model->selected>=6) return DFB_INVARG;
    const uint64_t start=clock->now_ms();
    if(clock->cancelled()){result=DFB_FAILURE;goto cleanup;}
    /* Failed acquisitions may poison output pointers: only success grants ownership. */
    result=dfb->GetDisplayLayer(dfb,id,&layer);
    if(result!=DFB_OK){layer=NULL;goto cleanup;}
    if(!layer){result=DFB_FAILURE;goto cleanup;}
    DFBWindowDescription description={
        .flags=DWDESC_WIDTH|DWDESC_HEIGHT|DWDESC_POSX|DWDESC_POSY|DWDESC_OPTIONS|DWDESC_PIXELFORMAT,
        .width=1920,.height=1080,.posx=0,.posy=0,.options=DWOP_GHOST,.pixelformat=DSPF_ARGB
    };
    result=layer->CreateWindow(layer,&description,&window);
    if(result!=DFB_OK){window=NULL;goto cleanup;}
    if(!window){result=DFB_FAILURE;goto cleanup;}
    unsigned char opacity=255;
    TRY(window->GetOpacity(window,&opacity));
    if(opacity){result=DFB_FAILURE;goto cleanup;}
    result=window->GetSurface(window,&surface);
    if(result!=DFB_OK){surface=NULL;goto cleanup;}
    if(!surface){result=DFB_FAILURE;goto cleanup;}
    int width=0,height=0;DFBSurfacePixelFormat format=DSPF_UNKNOWN;
    TRY(surface->GetSize(surface,&width,&height));
    TRY(surface->GetPixelFormat(surface,&format));
    if(width!=1920||height!=1080||format!=DSPF_ARGB){result=DFB_FAILURE;goto cleanup;}
    result=window->CreateEventBuffer(window,&events);
    if(result!=DFB_OK){events=NULL;goto cleanup;}
    if(!events){result=DFB_FAILURE;goto cleanup;}
    TRY(window->SetOptions(window,DWOP_NONE));
    TRY(ui?ui->draw(surface,width,height,ui->context):launcher_draw(surface,width,height,model));
    if(clock->cancelled()){result=DFB_FAILURE;goto cleanup;}
    TRY(window->SetOpacity(window,255));
    TRY(window->RequestFocus(window));
    if(clock->presented)clock->presented();
    while(!model->exiting&&!clock->cancelled()) {
        uint64_t now=clock->now_ms();
        if(now<start){result=DFB_FAILURE;goto cleanup;}
        if(duration&&now-start>=duration)break;
        int dirty=0;
        if(input)for(unsigned count=0;count<64;++count) {
            enum launcher_key key;int down;
            int next=input(&key,&down);
            if(next==0)break;
            if(next!=1||key<0||key>=LAUNCH_KEY_COUNT||(down!=0&&down!=1)){result=DFB_FAILURE;goto cleanup;}
            dirty|=launcher_key(model,key,down);
            if(model->exiting)break;
        }
        for(unsigned count=0;count<64&&!model->exiting;++count) {
            DFBEvent event;
            result=events->GetEvent(events,&event);
            if(result==DFB_BUFFEREMPTY){result=DFB_OK;break;}
            if(result!=DFB_OK)goto cleanup;
            if(event.clazz!=DFEC_WINDOW)continue;
            if(!input&&(event.window.type==DWET_KEYDOWN||event.window.type==DWET_KEYUP))
                dirty|=launcher_key(model,translate(event.window.key_symbol),event.window.type==DWET_KEYDOWN);
            /* Hiding our own window for a live input makes the WM take focus away
             * (TV trial fmtv-20261118T063950Z). That is not ownership loss; focus is
             * requested again when the launcher is shown. */
            if(event.window.type==DWET_LOSTFOCUS&&hidden)continue;
            if(event.window.type==DWET_LOSTFOCUS||event.window.type==DWET_CLOSE||event.window.type==DWET_DESTROYED) {
                launcher_unfocus(model);model->exiting=1;forced=1;
                destroyed=event.window.type==DWET_DESTROYED;
            }
            if(model->exiting)break;
        }
        if(model->exiting)break;
        if(ui){int changed=ui->poll(ui->context);if(changed<0||changed>1){result=DFB_FAILURE;goto cleanup;}dirty|=changed;}
        if(dirty){
            /* Live input under the UI: hide the window (opacity 0) so the video
             * plane shows. DWOP_ALPHACHANNEL is not usable: vendor SetOptions
             * strips it from a window created without DWCAPS_ALPHACHANNEL. On
             * return, draw the launcher before making the window visible again. */
            int transparent=ui&&ui->transparent&&ui->transparent(ui->context);
            if(transparent&&!hidden){
                result=window->SetOpacity(window,0);
                if(result!=DFB_OK){if(ui->call_failed)ui->call_failed(ui->context,"SetOpacity",result);goto cleanup;}
                hidden=1;
            }
            TRY(ui?ui->draw(surface,width,height,ui->context):launcher_draw(surface,width,height,model));
            if(!transparent&&hidden){
                result=window->SetOpacity(window,255);
                if(result!=DFB_OK){if(ui->call_failed)ui->call_failed(ui->context,"SetOpacity",result);goto cleanup;}
                result=window->RequestFocus(window);
                if(result!=DFB_OK){if(ui->call_failed)ui->call_failed(ui->context,"RequestFocus",result);goto cleanup;}
                hidden=0;
            }
            if(clock->presented)clock->presented();
        }
        if(clock->wait_ms(20)!=0){if(!clock->cancelled())result=DFB_FAILURE;break;}
    }
cleanup:
    /* No opacity/resource release or released receipt before graceful settlement.
     * Poll without drawing or accepting new gestures while cancellation settles.
     * Forced loss is NOT graceful settlement and must never acknowledge handoff. */
    if(ui&&ui->prepare_release){
        int decision;
        if(result!=DFB_OK)forced=1;
        for(;;){
            int drained=release_events(events,&forced,&destroyed);
            decision=ui->prepare_release(ui->context,forced);
            if(forced||decision<0||decision>1)break;
            /* Settlement itself may race with a queued ownership-loss event. */
            if(decision==1){
                drained=release_events(events,&forced,&destroyed);
                if(forced){(void)ui->prepare_release(ui->context,1);break;}
                if(drained==1)break;
            }
            int changed=ui->poll(ui->context);
            if(changed<0||changed>1||clock->wait_ms(20)!=0)forced=1;
        }
        /* Forced loss cannot become a clean receipt even if the callback says
         * settled. Do not keep graphics on a foreign owner while waiting. */
        if(forced||decision!=1){clean=0;result=DFB_FAILURE;}
    }
    if(window&&!destroyed)RELEASE(window->SetOpacity(window,0));
    if(events)RELEASE(events->Release(events));
    if(surface)RELEASE(surface->Release(surface));
    if(window){if(!destroyed)RELEASE(window->Destroy(window));RELEASE(window->Release(window));}
    if(layer)RELEASE(layer->Release(layer));
    if(clean&&clock->released)clock->released();
    return result;
}
DFBResult launcher_run(IDirectFB *dfb, DFBDisplayLayerID id, unsigned duration, const struct launcher_clock *clock)
{
    return run(dfb,id,duration,clock,NULL,NULL,NULL);
}
DFBResult launcher_run_owned_input(IDirectFB *dfb, DFBDisplayLayerID id, unsigned duration,
                                  const struct launcher_clock *clock, launcher_input input)
{
    if(!input)return DFB_INVARG;
    return run(dfb,id,duration,clock,input,NULL,NULL);
}
DFBResult launcher_run_owned_model(IDirectFB *dfb, DFBDisplayLayerID id, unsigned duration,
                                  const struct launcher_clock *clock, launcher_input input,
                                  struct launcher_model *model)
{
    if(!input||!model)return DFB_INVARG;
    return run(dfb,id,duration,clock,input,model,NULL);
}
DFBResult launcher_run_owned_ui(IDirectFB *dfb, DFBDisplayLayerID id, unsigned duration,
                               const struct launcher_clock *clock, launcher_input input,
                               const struct launcher_presentation *ui)
{
    if(!input||!ui||!ui->draw||!ui->poll)return DFB_INVARG;
    return run(dfb,id,duration,clock,input,NULL,ui);
}
