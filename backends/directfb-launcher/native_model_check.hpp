// SPDX-License-Identifier: GPL-2.0-or-later
// Read-only model/observer check. No action invocation or app registration.
#ifndef ALVIDAA_NATIVE_MODEL_CHECK_HPP
#define ALVIDAA_NATIVE_MODEL_CHECK_HPP
#include "native_model_interface.hpp"
#include <mutex>
#include <cxxabi.h>
#include <typeinfo>
#include <csignal>
#include <stdio.h>
#include <ctime>
#include <dlfcn.h>
#include <unistd.h>
namespace native_model_check_detail {
template<class T> T symbol(const char* name) {
    void* address=dlsym(RTLD_DEFAULT,name);
    if(!address){dprintf(3,"{\"stage\":\"missing-model-symbol\"}\n");_exit(125);}
    return reinterpret_cast<T>(address);
}
}
class ModelCheckString final : public lomodelapi::ObserverString {
    std::mutex mutex_;
    std::string value_;
    unsigned samples_=0;
    bool invalid_=false;
public:
    void invalidated() override { std::lock_guard<std::mutex> lock(mutex_);invalid_=true; }
    void changed(const std::string& value) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if(value.size()>4096){invalid_=true;return;}
        value_=value;++samples_;
    }
    void diagnose(const char* property) {
        std::lock_guard<std::mutex> lock(mutex_);
        dprintf(3,"{\"stage\":\"observer-diagnostic\",\"property\":\"%s\",\"samples\":%u,\"invalidated\":%s,\"observedBytes\":%u}\n",property,samples_,invalid_?"true":"false",unsigned(value_.size()));
    }
    bool matches(const std::string& value) {
        std::lock_guard<std::mutex> lock(mutex_);
        return !invalid_&&samples_&&value_==value;
    }
};
class ModelCheckInt64 final : public lomodelapi::ObserverNumericInt64 {
    std::mutex mutex_;long long value_=0;unsigned samples_=0;bool invalid_=false;
public:
    void invalidated() override {std::lock_guard<std::mutex> lock(mutex_);invalid_=true;}
    void changed(long long value) override {std::lock_guard<std::mutex> lock(mutex_);value_=value;++samples_;}
    void diagnose(long long value,bool advanced) {
        std::lock_guard<std::mutex> lock(mutex_);
        dprintf(3,"{\"stage\":\"clock-observer-check\",\"samples\":%u,\"invalidated\":%s,\"getterAdvanced\":%s,\"matches\":%s}\n",samples_,invalid_?"true":"false",advanced?"true":"false",samples_&&!invalid_&&value_==value?"true":"false");
    }
};
static bool native_model_check(void* server,const volatile sig_atomic_t* stop) {
    using native_model_check_detail::symbol;
    if(!dlopen("/usr/local/lib/libmodel-rpc-client.so",RTLD_NOW|RTLD_GLOBAL))return false;
    auto create=symbol<void*(*)(void*)>("_ZN10lomodelrpc30createRemoteModelRootInterfaceEP17_lmqServer_struct");
    auto type=symbol<int(*)(void*,const std::string&)>("_ZN10lomodelrpc17RootInterfaceImpl13getObjectTypeERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
    auto connect=symbol<int(*)(void*,const std::string&,lomodelapi::Observer*,void*&)>("_ZN10lomodelrpc17RootInterfaceImpl7connectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverERPNS9_6AccessE");
    auto disconnect=symbol<void(*)(void*,const std::string&,lomodelapi::Observer*,void*)>("_ZN10lomodelrpc17RootInterfaceImpl10disconnectERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEPN10lomodelapi8ObserverEPNS9_6AccessE");
    auto get=symbol<void(*)(void*,std::string&)>("_ZN10lomodelrpc16AccessStringImpl8getValueERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
    auto destroy=symbol<void(*)(void*)>("_ZN10lomodelrpc31destroyRemoteModelRootInterfaceEPN10lomodelapi13RootInterfaceE");
    void* root=create(server);if(!root)return false;
    bool ok=true;
    for(const char* property:{"kilby.sl2.action.source.switch","kilby.sl2.hdr.player.state","kilby.sl2.hdr.recorder.permanent.expand","kilby.sl2.i32.parental.lock.switch.mode","kilby.sl2.string.datetime.time.utc","kilby.sl2.i64.datetime.local.time"})
        dprintf(3,"{\"stage\":\"model-type\",\"property\":\"%s\",\"type\":%d}\n",property,type(root,property));
    ModelCheckString current,status;
    struct Connection {const char* property;ModelCheckString* observer;void* access;std::string value;};
    Connection connections[]={
        {"kilby.sl2.str.source.app.current",&current,nullptr,{}},
        {"kilby.sl2.str.source.app.status",&status,nullptr,{}}
    };
    for(auto& c:connections){
        const std::string key(c.property);
        if(type(root,key)!=2){ok=false;break;}
        auto base=symbol<const __cxxabiv1::__class_type_info*>("_ZTIN10lomodelapi8ObserverE");
        auto typed=symbol<const __cxxabiv1::__class_type_info*>("_ZTIN10lomodelapi14ObserverStringE");
        bool cast_matches=__cxxabiv1::__dynamic_cast(c.observer,base,typed,0)==c.observer;
        dprintf(3,"{\"stage\":\"observer-rtti\",\"baseEqual\":%s,\"stringEqual\":%s,\"castMatches\":%s}\n",typeid(lomodelapi::Observer)==*base?"true":"false",typeid(lomodelapi::ObserverString)==*typed?"true":"false",cast_matches?"true":"false");
        int result=connect(root,key,c.observer,c.access);
        if(result<0||!c.access){ok=false;break;}
        const auto vtable=*reinterpret_cast<const std::ptrdiff_t* const*>(c.access);
        if(vtable[-2]!=0){ok=false;break;}
        get(c.access,c.value);
    }
    if(ok){
        dprintf(3,"{\"stage\":\"observers-ready\"}\n");
        for(unsigned wait=0;wait<350&&!*stop;++wait){
            bool matched=true;
            for(auto& c:connections){get(c.access,c.value);matched=matched&&c.observer->matches(c.value);}
            if(matched)break;
            timespec delay={0,20000000};nanosleep(&delay,nullptr);
        }
    }
    for(auto& c:connections){
        c.observer->diagnose(c.property);
        bool matched=!c.value.empty()&&c.observer->matches(c.value);
        dprintf(3,"{\"stage\":\"model-observer-check\",\"property\":\"%s\",\"matched\":%s,\"bytes\":%u}\n",c.property,matched?"true":"false",unsigned(c.value.size()));
        if(c.access)disconnect(root,c.property,c.observer,c.access);
        ok=ok&&matched;
    }
    const std::string clock_key("kilby.sl2.i64.datetime.local.time");
    if(type(root,clock_key)==8){
        ModelCheckInt64 observer;void* access=nullptr;
        int result=connect(root,clock_key,&observer,access);
        if(result>=0&&access){
            auto read_clock=symbol<long long(*)(void*)>("_ZN10lomodelrpc22AccessNumericInt64Impl8getValueEv");
            const auto table=*reinterpret_cast<const std::ptrdiff_t* const*>(access);
            if(table[-2]==0){
                long long first=read_clock(access),value=first;
                for(unsigned i=0;i<150&&!*stop;++i){timespec delay={0,20000000};nanosleep(&delay,nullptr);value=read_clock(access);}
                observer.diagnose(value,value!=first);
            }else dprintf(3,"{\"stage\":\"clock-access-offset-mismatch\"}\n");
            disconnect(root,clock_key,&observer,access);
        }
    }
    destroy(root);return ok;
}
#endif
