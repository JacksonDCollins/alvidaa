/* MIT */
#include "presentation.hpp"
#include <cstring>
#include <ctime>
namespace alvidaa {
uint64_t Presentation::monotonicMs(){timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_nsec)/1000000;}
int64_t Presentation::wallMs(){timespec t;clock_gettime(CLOCK_REALTIME,&t);return int64_t(t.tv_sec)*1000+t.tv_nsec/1000000;}
Presentation::Presentation(int assets,int state,Hooks hooks):shell(assets,state,hooks){interface.draw=draw;interface.poll=poll;interface.context=this;interface.prepare_release=prepareRelease;interface.transparent=nullptr;interface.call_failed=nullptr;resume();}
void Presentation::resume(){const auto now=monotonicMs();const auto wall=wallMs();shell.resume(now,wall);shell.tick(now,wall);}
bool Presentation::suspend(){return shell.suspend();}
int Presentation::prepareRelease(void *context,int forced){auto *p=static_cast<Presentation*>(context);bool settled=p->suspend();return forced?-1:settled?1:0;}
int Presentation::poll(void *context){auto *p=static_cast<Presentation*>(context);return p->shell.tick(monotonicMs(),wallMs())?1:0;}
DFBResult Presentation::draw(IDirectFBSurface *surface,int width,int height,void *context){
 auto *p=static_cast<Presentation*>(context);
 if(!surface||width!=1920||height!=1080||!p->shell.render(surface))return DFB_FAILURE;
 if(p->shell.presentedOnWindow())return DFB_OK; // GPU swapped it, or nothing changed since
 if(!p->shell.pixels())return DFB_FAILURE;
 timespec t0;clock_gettime(CLOCK_MONOTONIC,&t0);
 void *pixels=nullptr;int pitch=0;DFBResult result=surface->Lock(surface,DSLF_WRITE,&pixels,&pitch);
 if(result!=DFB_OK)return result;
 if(!pixels||pitch<1920*4||pitch>65536){surface->Unlock(surface);return DFB_FAILURE;}
 for(int y=0;y<1080;y++)std::memcpy(static_cast<unsigned char*>(pixels)+size_t(y)*size_t(pitch),p->shell.pixels()+size_t(y)*1920,1920*4);
 result=surface->Unlock(surface);if(result!=DFB_OK)return result;
 result=surface->Flip(surface,nullptr,DSFLIP_WAITFORSYNC);
 if(result==DFB_OK){timespec t1;clock_gettime(CLOCK_MONOTONIC,&t1);p->shell.notePresent(uint64_t((t1.tv_sec-t0.tv_sec)*1000000000LL+(t1.tv_nsec-t0.tv_nsec)));}
 return result;
}
}
