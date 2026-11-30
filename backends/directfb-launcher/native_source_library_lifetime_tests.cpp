// SPDX-License-Identifier: GPL-2.0-or-later
// Host-only residency regression: deliberately NOT linked against the fake DSO.
#include "native_source_rpc.hpp"
#include <cassert>
#include <cstring>
#include <iostream>

static const char* fakeLibrary;
extern "C" void* __real_dlopen(const char*,int);
extern "C" void* __wrap_dlopen(const char* path,int flags){
    assert(std::strcmp(path,"/usr/local/lib/libmodel-rpc-client.so")==0);
    return __real_dlopen(fakeLibrary,flags);
}
int main(int argc,char** argv){
    assert(argc==2);fakeLibrary=argv[1];
    assert(!__real_dlopen(fakeLibrary,RTLD_NOW|RTLD_NOLOAD));
    std::unique_ptr<NativeModelService> owner(new NativeModelService(nullptr));
    assert(owner->healthy());
    std::unique_ptr<native_source::Rpc> rpc(new native_source::Rpc(*owner,[](std::string& value){value="host-only-idle";return true;}));
    assert(rpc->healthy());

    void* inspection=__real_dlopen(fakeLibrary,RTLD_NOW|RTLD_NOLOAD);assert(inspection);
    auto late=reinterpret_cast<void(*)()>(dlsym(inspection,"fake_late_callbacks"));assert(late);
    auto destroys=reinterpret_cast<int(*)()>(dlsym(inspection,"fake_destroys"));assert(destroys);
    // Function pointers do not own a loader reference. Drop ours before teardown.
    assert(dlclose(inspection)==0);
    owner.reset();assert(!rpc->healthy());rpc.reset();

    inspection=__real_dlopen(fakeLibrary,RTLD_NOW|RTLD_NOLOAD);assert(inspection);
    assert(dlclose(inspection)==0); // Do not let the residency check pin callbacks.
    assert(destroys()==1);
    // The fake emits only to source observers (indices >= 3), never the original
    // owner observers. Their callback quiescence is explicitly NOT this guarantee.
    late();
    std::cout<<"native_source_library_lifetime: owner/adapter destroyed, inspection references closed, late source callbacks safe\n";
}
