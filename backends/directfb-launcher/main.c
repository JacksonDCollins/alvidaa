/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "launcher.h"
#include "loader_gate.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static volatile sig_atomic_t stopped;
static unsigned frames;
static int window_released;
static void released(void) { window_released=1; }
static void stop(int signal_number) { (void)signal_number;stopped=1; }
static int cancelled(void) { return stopped||alvidaa_loader_cancelled(); }
static uint64_t now_ms(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t)!=0){stopped=1;return 0;}
    return (uint64_t)t.tv_sec*1000+(uint64_t)t.tv_nsec/1000000;
}
static int wait_ms(unsigned ms) {
    struct timespec t={ms/1000,(long)(ms%1000)*1000000L};
    while(!cancelled()&&nanosleep(&t,&t)!=0)if(errno!=EINTR)return -1;
    return cancelled()?-1:0;
}
static int report_status(const char *text, size_t length) {
    while(length) {
        ssize_t n=write(5,text,length);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){stopped=1;return 0;}
        text+=n;length-=(size_t)n;
    }
    return 1;
}
static void presented(void) {
    char text[64];int n=snprintf(text,sizeof(text),"FRAME %u\n",++frames);
    if(n<=0||(size_t)n>=sizeof(text)||!report_status(text,(size_t)n))stopped=1;
}
int main(int argc,char **argv)
{
    if(!alvidaa_loader_enter_main())return 125;
    if(argc!=3||strcmp(argv[1],"--duration-ms"))return 2;
    errno=0;char *end=NULL;unsigned long duration=strtoul(argv[2],&end,10);
    if(errno||!argv[2][0]||*end||duration>600000)return 2;
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);signal(SIGPIPE,SIG_IGN);
    int status_flags=fcntl(5,F_GETFL);
    if(status_flags<0||fcntl(5,F_SETFL,status_flags|O_NONBLOCK)<0)return 1;
    /* Keep vendor code mapped: its internal threads may retain pointers. */
    void *library=dlopen("/mslib/libdirectfb-1.4.so.0.2.0",RTLD_NOW|RTLD_GLOBAL);
    if(!library)return 1;
    const char *(*version)(unsigned,unsigned,unsigned)=dlsym(library,"DirectFBCheckVersion");
    DFBResult (*init)(int *,char ***)=dlsym(library,"DirectFBInit");
    DFBResult (*option)(const char *,const char *)=dlsym(library,"DirectFBSetOption");
    DFBResult (*create)(IDirectFB **)=dlsym(library,"DirectFBCreate");
    if(!version||!init||!option||!create||version(1,4,2)||cancelled())return 1;
    char name[]="alvidaa-directfb-launcher";char *args[]={name,NULL};char **native_argv=args;int native_argc=1;
    if(init(&native_argc,&native_argv)!=DFB_OK)return 1;
    const struct {const char *name,*value;} options[]={
        {"session","0"},{"force-slave",NULL},{"no-init-layer",NULL},{"no-sighandler",NULL}
    };
    for(unsigned i=0;i<sizeof(options)/sizeof(options[0]);++i)
        if(cancelled()||option(options[i].name,options[i].value)!=DFB_OK)return 1;
    IDirectFB *dfb=NULL;
    if(cancelled()||create(&dfb)!=DFB_OK||!dfb)return 1;
    const struct launcher_clock timing={now_ms,cancelled,wait_ms,presented,released};
    uint64_t start=now_ms();
    DFBResult result=launcher_run(dfb,1,(unsigned)duration,&timing);
    DFBResult released=dfb->Release(dfb);
    if(result==DFB_OK)result=released;
    char text[96];int n=snprintf(text,sizeof(text),"DONE %d %u %llu %d\n",result,frames,(unsigned long long)(now_ms()-start),window_released&&released==DFB_OK);
    if(n<=0||(size_t)n>=sizeof(text)||!report_status(text,(size_t)n))return 1;
    return result==DFB_OK?0:1;
}
