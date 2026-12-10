// SPDX-License-Identifier: MIT
// Real host shared object: no vendor code, network or target access.
#include "native_model_interface.hpp"
#include "native_source_fake.hpp"
#include <atomic>
#include <cassert>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <chrono>
#include <typeinfo>
#include <stdexcept>

namespace {
std::atomic<int> creates{0},destroys{0},connections{0},invocations{0},overlaps{0},disconnects{0},active{0};
struct Call {Call(){if(active.fetch_add(1))++overlaps;std::this_thread::yield();}~Call(){--active;}};
struct Root {bool alive=true;};
std::ptrdiff_t table[]={0,0,0},badTable[]={1,0,0};
struct Access {const std::ptrdiff_t* vtable=table+2;Root* root;std::string key;lomodelapi::Observer* observer;};
std::vector<lomodelapi::Observer*> observers;
int connects=0,failAt=0,failMode=0,readEvent=0,invokeMode=0,hdrValue=0;
bool hdrPresent=true;
std::atomic<int> reads{0};std::atomic<bool> forbidReads{false};
void (*lastGetterHook)()=nullptr;void (*invokeHook)()=nullptr;
void reading(){assert(!forbidReads.load());++reads;}
std::mutex waitMutex;std::condition_variable waitCV;bool blockInvoke=false,entered=false,blockGetter=false,getterEntered=false;
int objectType(const std::string& key){
    if(key=="kilby.sl2.vint.tvservice.askRelease")return 0;
    if(!hdrPresent&&(key=="kilby.sl2.hdr.player.state"||key=="kilby.sl2.hdr.recorder.permanent.expand"))return 0;
    if(key.find("action.")!=std::string::npos)return 5;
    if(key.find("vstr.")!=std::string::npos)return 4;
    if(key.find("str.")!=std::string::npos)return 2;
    return 1;
}
void emit(lomodelapi::Observer* observer,int kind){
    if(!observer)return;
    if(kind==1){observer->invalidated();return;}
    if(auto* s=dynamic_cast<lomodelapi::ObserverString*>(observer))s->changed(kind==2?std::string(2049,'x'):"HDMI1");
    if(auto* a=dynamic_cast<lomodelapi::ObserverAction*>(observer)){
        if(kind==3)a->error(17,-1);
        else a->result(17,kind==2?std::vector<lomodelapi::Argument>(33,{0,"x"}):std::vector<lomodelapi::Argument>{{0,"fake-ack"}});
    }
}
}
extern "C" int fake_creates(){return creates;}
extern "C" int fake_destroys(){return destroys;}
extern "C" int fake_connections(){return connections;}
extern "C" int fake_invocations(){return invocations;}
extern "C" int fake_overlaps(){return overlaps;}
extern "C" int fake_disconnects(){return disconnects;}
extern "C" void fake_fail_connect(int ordinal,int mode){failAt=ordinal;failMode=mode;}
extern "C" void fake_emit(int observer,int kind){emit(observers.at(observer),kind);}
extern "C" void fake_read_event(int kind){readEvent=kind;}
extern "C" void fake_last_getter_hook(void (*hook)()){lastGetterHook=hook;}
extern "C" void fake_invoke_hook(void (*hook)()){invokeHook=hook;}
extern "C" void fake_invoke_mode(int mode){invokeMode=mode;}
extern "C" void fake_hdr_policy(bool present,int value){hdrPresent=present;hdrValue=value;}
extern "C" void fake_forbid_reads(bool value){forbidReads=value;}
extern "C" int fake_reads(){return reads;}
extern "C" void fake_block_getter(){std::lock_guard<std::mutex> lock(waitMutex);blockGetter=true;getterEntered=false;}
extern "C" void fake_wait_getter(){std::unique_lock<std::mutex> lock(waitMutex);waitCV.wait(lock,[]{return getterEntered;});}
extern "C" void fake_release_getter(){std::lock_guard<std::mutex> lock(waitMutex);blockGetter=false;waitCV.notify_all();}
extern "C" void fake_block_invoke(){std::lock_guard<std::mutex> lock(waitMutex);blockInvoke=true;entered=false;}
extern "C" void fake_wait_invoke(){std::unique_lock<std::mutex> lock(waitMutex);waitCV.wait(lock,[]{return entered;});}
extern "C" void fake_release_invoke(){std::lock_guard<std::mutex> lock(waitMutex);blockInvoke=false;waitCV.notify_all();}
extern "C" void fake_late_callbacks(){for(size_t i=3;i<observers.size();++i){emit(observers[i],0);emit(observers[i],1);emit(observers[i],3);}}

extern "C" void* factory(void*) asm("_ZN10lomodelrpc30createRemoteModelRootInterfaceEP17_lmqServer_struct");
extern "C" void* factory(void*){Call call;++creates;return new Root;}
extern "C" void destroy(void*) asm("_ZN10lomodelrpc31destroyRemoteModelRootInterfaceEPN10lomodelapi13RootInterfaceE");
extern "C" void destroy(void* p){Call call;auto* root=static_cast<Root*>(p);assert(root->alive&&connections==0);fake_late_callbacks();root->alive=false;++destroys;delete root;}
extern "C" int object_type(void*,const std::string&) asm("_ZN10lomodelrpc17RootInterfaceImpl13getObjectTypeERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
extern "C" int object_type(void* p,const std::string& key){Call call;reading();assert(static_cast<Root*>(p)->alive);return objectType(key);}
extern "C" int connect_access(void*,const std::string&,lomodelapi::Observer*,void*&) asm("_ZN10lomodelrpc17RootInterfaceImpl7connectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverERPNS9_6AccessE");
extern "C" int connect_access(void* p,const std::string& key,lomodelapi::Observer* observer,void*& out){
    Call call;auto* root=static_cast<Root*>(p);assert(root->alive);++connects;
    if(connects==failAt&&failMode==1)return -1;
    auto* access=new Access;access->root=root;access->key=key;access->observer=observer;out=access;++connections;
    if(observer)observers.push_back(observer);
    if(connects==failAt){if(failMode==2)return -1;if(failMode==3)access->vtable=badTable+2;if(failMode==4)observer->invalidated();}
    return 0;
}
extern "C" void disconnect_access(void*,const std::string&,lomodelapi::Observer*,void*) asm("_ZN10lomodelrpc17RootInterfaceImpl10disconnectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverEPNS9_6AccessE");
extern "C" void disconnect_access(void* p,const std::string&,lomodelapi::Observer* observer,void* value){
    Call call;assert(static_cast<Root*>(p)->alive);auto* access=static_cast<Access*>(value);assert(access->observer==observer);
    // Reentrant callbacks at the exact disconnect seam, on both observer types.
    emit(observer,0);emit(observer,1);delete access;--connections;++disconnects;
}
extern "C" void get_string(void*,std::string&) asm("_ZN10lomodelrpc16AccessStringImpl8getValueERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
extern "C" void get_string(void* p,std::string& out){
    Call call;reading();auto* a=static_cast<Access*>(p);assert(a->root->alive);
    out=a->key.find("input.current")!=std::string::npos?"HDMI3":a->key.find("str.source")!=std::string::npos?"fake-state":"";
    if(a->key=="kilby.sl2.str.hotelmode.source.lock"){
        {std::unique_lock<std::mutex> lock(waitMutex);getterEntered=true;waitCV.notify_all();waitCV.wait(lock,[]{return !blockGetter;});}
        if(lastGetterHook)lastGetterHook();
    }
    if(readEvent&&a->observer){int kind=readEvent;readEvent=0;emit(a->observer,kind==1?0:1);}
}
extern "C" int get_integer(void*) asm("_ZN10lomodelrpc24AccessNumericIntegerImpl8getValueEv");
extern "C" int get_integer(void* p){
    Call call;reading();auto* a=static_cast<Access*>(p);assert(a->root->alive);
    if(a->key=="kilby.sl2.hdr.player.state"||a->key=="kilby.sl2.hdr.recorder.permanent.expand")return hdrValue;
    return a->key.find("eula.dpp.")!=std::string::npos?1:0;
}
extern "C" void get_size(void*,int&) asm("_ZN10lomodelrpc22AccessVectorStringImpl7getSizeERi");
extern "C" void get_size(void* p,int& size){Call call;reading();assert(static_cast<Access*>(p)->root->alive);size=8;}
extern "C" void get_vector(void*,std::vector<std::string>&) asm("_ZN10lomodelrpc22AccessVectorStringImpl9getVectorERSt6vectorINSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEESaIS7_EE");
extern "C" void get_vector(void* p,std::vector<std::string>& out){Call call;reading();assert(static_cast<Access*>(p)->root->alive);out={"HDMI3","2","HDMI3","fake","HDMI1","2","HDMI1","fake"};}
extern "C" void invoke_action(void*,unsigned&,const std::vector<lomodelapi::Argument>&) asm("_ZN10lomodelrpc16AccessActionImpl6invokeERjRKSt6vectorIN10lomodelapi8ArgumentESaIS4_EE");
extern "C" void invoke_action(void* p,unsigned& request,const std::vector<lomodelapi::Argument>& args){
    Call call;auto* a=static_cast<Access*>(p);assert(a->root->alive);assert(args.size()==4);++invocations;
    {std::unique_lock<std::mutex> lock(waitMutex);entered=true;waitCV.notify_all();waitCV.wait(lock,[]{return !blockInvoke;});}
    if(invokeHook)invokeHook();
    if(invokeMode==1)throw std::runtime_error("host send outcome unavailable");
    request=invokeMode==3?0:17;
    emit(a->observer,invokeMode==2?1:invokeMode==4?3:0);assert(a->root->alive);
}
// Force the shared ABI RTTI to be exported even under host linker differences.
extern "C" const std::type_info* fake_rtti(int n){return n==0?&typeid(lomodelapi::Observer):n==1?&typeid(lomodelapi::ObserverString):&typeid(lomodelapi::ObserverAction);}
