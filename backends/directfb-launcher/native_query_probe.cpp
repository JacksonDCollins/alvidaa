// SPDX-License-Identifier: GPL-2.0-or-later
// Firmware: 55A7KAU / V0000.09.09O.P1015; not a portable native SDK.
// Execute only through a library/hash-pinning controller with a private stage
// under canonical sticky /dev/shm and a separate fd3 receipt pipe.
// Firmware-pinned, bounded read-only bootstrap experiment. No app registration,
// focus, launch, input, graphics, volume writes or persistence APIs are resolved.
#include "native_model_interface.hpp"
#include <atomic>
#include <dlfcn.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <grp.h>
#include <unistd.h>
#include <stdio.h>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>
static const char proxy_ctor[] = "_ZN3lmq2r23tcp5ProxyC1ERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEESA_b";
static const char proxy_init[] = "_ZN3lmq2r23tcp5Proxy10initializeEv";
static const char proxy_server[] = "_ZN3lmq2r23tcp5Proxy9getServerEv";
static const char process_get[] = "_ZN5frame7Process11getInstanceEv";
static const char process_server[] = "_ZN5frame7Process12setLmqServerEP17_lmqServer_struct";
static const char process_spawn[] = "_ZN5frame7Process5spawnEv";
static const char apm_factory[] = "_ZN2hs9apmclient14ApmClientProxy21CreateAppManagerProxyEv";
static const char apm_client[] = "_ZN2hs9apmclient16AppManagerClient11getInstanceEv";
static const char model_create[] = "_ZN10lomodelrpc30createRemoteModelRootInterfaceEP17_lmqServer_struct";
static const char model_type[] = "_ZN10lomodelrpc17RootInterfaceImpl13getObjectTypeERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE";
static const char model_connect[] = "_ZN10lomodelrpc17RootInterfaceImpl7connectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverERPNS9_6AccessE";
static const char model_disconnect[] = "_ZN10lomodelrpc17RootInterfaceImpl10disconnectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverEPNS9_6AccessE";
static const char model_string[] = "_ZN10lomodelrpc16AccessStringImpl8getValueERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE";
static const char model_destroy[] = "_ZN10lomodelrpc31destroyRemoteModelRootInterfaceEPN10lomodelapi13RootInterfaceE";
static_assert(sizeof(void*) == 4 && sizeof(std::string) == 24, "ARM C++11 ABI required");
static void receipt(const char* stage) { dprintf(3,"{\"stage\":\"%s\"}\n",stage); }
static void deadline(int) { const char msg[]="{\"stage\":\"deadline\"}\n"; write(3,msg,sizeof(msg)-1); _exit(124); }
template<class T> static T symbol(const char* name) {
    void* p=dlsym(RTLD_DEFAULT,name);
    if (!p) { dprintf(3,"{\"stage\":\"missing-symbol\"}\n"); _exit(125); }
    return reinterpret_cast<T>(p);
}
// Candidate integer ABI recovered from the pinned client's call at 4198f7f8:
// destructor/destructor/invalidation, then changed(int) at virtual offset 0xc.
// This probe installs it only on the fixed, non-secret volume property.
namespace lomodelapi {
class ObserverNumericInteger : public Observer {
public:
    virtual void changed(int) = 0;
};
}
class NumericProbeObserver : public lomodelapi::ObserverNumericInteger {
public:
    std::atomic<unsigned> count{0},invalidations{0};
    std::atomic<int> value{0};
    void invalidated() override {++invalidations;}
    void changed(int next) override {value.store(next);++count;}
};
static_assert(ATOMIC_INT_LOCK_FREE==2,"Probe callbacks require lock-free integer atomics");
static void numeric_observer_probe(void* root) {
    const std::string key("kilby.sl2.i32.sound.main.volume");
    if(symbol<int(*)(void*,const std::string&)>(model_type)(root,key)!=1)_exit(126);
    // Retain storage until _exit ends every thread. A quiet interval is not a
    // vendor disconnect lifetime guarantee and does not authorize destruction.
    auto* observer=new NumericProbeObserver;
    // Reproduce the library's cross-DSO type check without invoking a callback.
    // This establishes RTTI compatibility only, not backend notification delivery.
    void* vendor=dlopen("/usr/local/lib/libmodel-rpc-client.so",RTLD_NOW|RTLD_NOLOAD);
    if(!vendor)_exit(126);
    const void* base=dlsym(vendor,"_ZTIN10lomodelapi8ObserverE");
    const void* numeric=dlsym(vendor,"_ZTIN10lomodelapi22ObserverNumericIntegerE");
    if(!base||!numeric)_exit(126);
    auto cast=symbol<void*(*)(const void*,const void*,const void*,std::ptrdiff_t)>("__dynamic_cast");
    const bool compatible=cast(static_cast<lomodelapi::Observer*>(observer),base,numeric,0)==
        static_cast<lomodelapi::ObserverNumericInteger*>(observer);
    dprintf(3,"{\"stage\":\"numeric-observer-rtti\",\"vendorTypes\":true,\"compatible\":%s}\n",compatible?"true":"false");
    if(!compatible)_exit(126);
    void* access=nullptr;
    if(symbol<int(*)(void*,const std::string&,void*,void*&)>(model_connect)(root,key,observer,access)<0||!access)_exit(126);
    if((*reinterpret_cast<const std::ptrdiff_t* const*>(access))[-2]!=0)_exit(126);
    auto get=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl8getValueEv");
    const int initial=get(access);
    const int minimum=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl6getMinEv")(access);
    const int maximum=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl6getMaxEv")(access);
    for(unsigned wait=0;wait<100&&!observer->count.load();++wait)usleep(20000);
    const int current=get(access),observed=observer->value.load();
    const unsigned notifications=observer->count.load(),invalid=observer->invalidations.load();
    dprintf(3,"{\"stage\":\"numeric-observer-initial\",\"minimum\":%d,\"maximum\":%d,\"initial\":%d,\"current\":%d,\"observed\":%d,\"notifications\":%u,\"invalidations\":%u}\n",minimum,maximum,initial,current,observed,notifications,invalid);
    // Existing populated accesses do not replay their initial cache on connect.
    // Silence is inconclusive; it must not be promoted to delivery qualification.
    if(minimum>maximum||initial<minimum||initial>maximum||current<minimum||current>maximum||
       (notifications&&current!=observed)||invalid)_exit(126);
    symbol<void(*)(void*,const std::string&,void*,void*)>(model_disconnect)(root,key,observer,access);
    const unsigned disconnected=observer->count.load();usleep(250000);
    dprintf(3,"{\"stage\":\"numeric-observer-disconnected\",\"notificationsAtDisconnect\":%u,\"notificationsAfterWait\":%u,\"storageRetained\":true}\n",disconnected,observer->count.load());
    if(disconnected!=observer->count.load())_exit(126);
}
int main(int argc,char** argv) {
    if(argc!=2 || (strcmp(argv[1],"--native-read-only")&&strcmp(argv[1],"--native-device-read-only")&&strcmp(argv[1],"--native-numeric-observer-read-only"))) return 125;
    const bool device=!strcmp(argv[1],"--native-device-read-only");
    const bool numeric=!strcmp(argv[1],"--native-numeric-observer-read-only");
    struct stat report={};
    if(fstat(3,&report) || (!S_ISFIFO(report.st_mode) && !S_ISSOCK(report.st_mode))) return 125;
    const pid_t parent=getppid();
    if(parent<=1 || geteuid()!=0) return 125;
    struct rlimit core={0,0}, cpu={5,5}, memory={192UL*1024*1024,192UL*1024*1024};
    if(setrlimit(RLIMIT_CORE,&core) || setrlimit(RLIMIT_CPU,&cpu) || setrlimit(RLIMIT_AS,&memory)) return 125;
    if(setgroups(0,nullptr) || setgid(311) || setuid(311)) return 125;
    if(prctl(PR_SET_PDEATHSIG,SIGKILL) || getppid()!=parent || prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)) return 125;
    if(prctl(PR_SET_NAME,"alvidaa-query",0,0,0)) return 125;
    struct sigaction sa={}; sa.sa_handler=deadline; sigemptyset(&sa.sa_mask);
    if(sigaction(SIGALRM,&sa,nullptr)) return 125;
    alarm(12);
    receipt("guarded-uid311");
    for(const char* lib:{"/usr/local/lib/libframe.so","/usr/local/lib/libcsp-lmq-r2tcp.so","/usr/local/lib/libapp-manager-client.so","/usr/local/lib/libmodel-rpc-client.so"}) {
        if(!dlopen(lib,RTLD_NOW|RTLD_GLOBAL)) { dprintf(2,"dlopen: %s\n",dlerror()); receipt("load-failed"); _exit(125); }
    }
    receipt("libraries-loaded");
    symbol<void(*)()>("cspOsalInitOnce")();
    symbol<void(*)()>("cspOsalInitThread")();
    receipt("osal-ready");
    symbol<void(*)()>("cspDebugInit")();
    receipt("debug-ready");
    // Exact native operator-new size from FrameComponent::startupProxyMessaging.
    alignas(8) unsigned char proxy[0x1078]={};
    const std::string host("127.0.0.1"), port("12321");
    symbol<void(*)(void*,const std::string&,const std::string&,bool)>(proxy_ctor)(proxy,host,port,false);
    receipt("proxy-constructed");
    int result=symbol<int(*)(void*)>(proxy_init)(proxy);
    dprintf(3,"{\"stage\":\"transport-initialized\",\"result\":%d}\n",result);
    if(result) _exit(126);
    void* server=symbol<void*(*)(void*)>(proxy_server)(proxy);
    if(!server) _exit(126);
    // Native Process is an eight-byte shared handle, returned through ARM sret.
    alignas(8) unsigned char process[8]={};
    symbol<void(*)(void*)>(process_get)(process);
    symbol<void(*)(void*,void*)>(process_server)(process,server);
    symbol<void(*)(void*)>(process_spawn)(process);
    receipt("frame-running");
    symbol<void(*)()>(apm_factory)();
    void* client=symbol<void*(*)()>(apm_client)();
    if(!client) { receipt("client-unavailable"); _exit(126); }
    receipt("app-manager-client-ready");
    void* root=symbol<void*(*)(void*)>(model_create)(server);
    if(!root) { receipt("model-unavailable"); _exit(126); }
    receipt("model-ready");
    const std::string known("kilby.sl2.i32.sound.main.volume"), absent("alvidaa.query.nonexistent.readonly");
    auto type=symbol<int(*)(void*,const std::string&)>(model_type);
    const int known_type=type(root,known), absent_type=type(root,absent);
    dprintf(3,"{\"stage\":\"read-result\",\"knownType\":%d,\"absentType\":%d,\"uid\":%u}\n",known_type,absent_type,(unsigned)geteuid());
    for(const char* name:{"kilby.sl2.str.source.app.current","kilby.sl2.str.source.app.status"}) {
        const std::string key(name);
        if(type(root,key)!=2) { receipt("unexpected-state-type"); _exit(126); }
        void* access=nullptr;
        const int connected=symbol<int(*)(void*,const std::string&,void*,void*&)>(model_connect)(root,key,nullptr,access);
        if(connected<0 || !access) { receipt("state-connect-failed"); _exit(126); }
        // Root.connect returns AccessImpl::API pointer; native broker installs
        // the complete object's primary interface there for type 2 (string).
        const auto vtable=*reinterpret_cast<const std::ptrdiff_t* const*>(access);
        if(vtable[-2]!=0) { receipt("unexpected-interface-offset"); _exit(126); }
        std::string value;
        symbol<void(*)(void*,std::string&)>(model_string)(access,value);
        if(value.empty() || value.size()>1024) { receipt("invalid-state-value"); _exit(126); }
        std::string hex; const char digits[]="0123456789abcdef";
        for(unsigned char c:value) { hex+=digits[c>>4]; hex+=digits[c&15]; }
        dprintf(3,"{\"stage\":\"app-state-read\",\"property\":\"%s\",\"valueHex\":\"%s\"}\n",name,hex.c_str());
        symbol<void(*)(void*,const std::string&,void*,void*)>(model_disconnect)(root,key,nullptr,access);
    }
    if(device){
        // Read-only definitions recovered from the pinned P1015 SDK. Never resolve
        // setters, action invocation, app registration, focus or graphics here.
        const char* keys[]={"kilby.sl2.vstr.source.input.name","kilby.sl2.cec.input.names",
            "kilby.sl2.i32.parental.lock.switch.mode","kilby.sl2.str.parental.lock.inputSource",
            "kilby.sl2.i32.hotelmode.hotel.mode","kilby.sl2.str.hotelmode.source.lock",
            "kilby.sl2.str.source.input.current","kilby.sl2.str.source.last.source",
            "kilby.sl2.i32.app.setting.tts.support","kilby.sl2.i32.tts.menu.audio",
            "kilby.sl2.i32.tts.focus.menu.audio","kilby.sl2.str.tts.language",
            "kilby.sl2.i32.sound.main.volume","kilby.sl2.i32.sound.main.mute",
            "kilby.sl2.i32.sound.main.balance","kilby.sl2.i32.sound.headphone.volume",
            "kilby.sl2.i32.sound.lipsync","kilby.sl2.i32.video.backlight",
            "kilby.sl2.i32.video.brightness","kilby.sl2.i32.video.contrast",
            "kilby.sl2.i32.video.sharpness"};
        for(const char* name:keys){
            const std::string key(name);const int kind=type(root,key);
            dprintf(3,"{\"stage\":\"device-type\",\"property\":\"%s\",\"type\":%d}\n",name,kind);
            if(kind!=1&&kind!=2&&kind!=4)continue;
            void* access=nullptr;
            if(symbol<int(*)(void*,const std::string&,void*,void*&)>(model_connect)(root,key,nullptr,access)<0||!access)_exit(126);
            if((*reinterpret_cast<const std::ptrdiff_t* const*>(access))[-2]!=0)_exit(126);
            std::vector<std::string> values;
            if(kind==1){
                const int value=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl8getValueEv")(access);
                values.push_back(std::to_string(value));
                if(key.find("kilby.sl2.i32.sound.")==0||key.find("kilby.sl2.i32.video.")==0){
                    const int minimum=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl6getMinEv")(access);
                    const int maximum=symbol<int(*)(void*)>("_ZN10lomodelrpc24AccessNumericIntegerImpl6getMaxEv")(access);
                    if(minimum>maximum||value<minimum||value>maximum)_exit(126);
                    dprintf(3,"{\"stage\":\"device-range\",\"property\":\"%s\",\"minimum\":%d,\"maximum\":%d,\"value\":%d}\n",name,minimum,maximum,value);
                }
            }
            else if(kind==2){std::string value;symbol<void(*)(void*,std::string&)>(model_string)(access,value);values.push_back(value);}
            else{
                int size=-1;symbol<void(*)(void*,int&)>("_ZN10lomodelrpc22AccessVectorStringImpl7getSizeERi")(access,size);
                if(size<0||size>128)_exit(126);
                symbol<void(*)(void*,std::vector<std::string>&)>("_ZN10lomodelrpc22AccessVectorStringImpl9getVectorERSt6vectorINSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEESaIS7_EE")(access,values);
                if(values.size()>128)_exit(126);
            }
            symbol<void(*)(void*,const std::string&,void*,void*)>(model_disconnect)(root,key,nullptr,access);
            for(size_t i=0;i<values.size();++i){
                if(values[i].size()>512)_exit(126);
                std::string hex;const char digits[]="0123456789abcdef";
                for(unsigned char c:values[i]){hex+=digits[c>>4];hex+=digits[c&15];}
                dprintf(3,"{\"stage\":\"device-value\",\"property\":\"%s\",\"index\":%u,\"valueHex\":\"%s\"}\n",name,unsigned(i),hex.c_str());
            }
        }
    }
    if(numeric)numeric_observer_probe(root);
    symbol<void(*)(void*)>(model_destroy)(root);
    receipt("model-destroyed");
    receipt("query-complete");
    // One-shot probe: exit all threads together. Do not destroy the transport
    // under a running framework task or run unverified static teardown paths.
    _exit(known_type==1 && absent_type==0 ? 0 : 126);
}
