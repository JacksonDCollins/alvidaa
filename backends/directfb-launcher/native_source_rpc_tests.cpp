// SPDX-License-Identifier: MIT
// Host-only tests of production transport against a real, synthetic shared object.
#include "native_source_rpc.hpp"
#include "native_source_model.hpp"
#include "native_settings_rpc.hpp"
#include "native_source_fake.hpp"
#include <cassert>
#include <chrono>
#include <future>
#include <iostream>
#include <thread>
#include <cstring>

using native_source::Rpc;
using native_source::SubmitResult;
using native_source::Snapshot;
static const char* fakeLibrary;
extern "C" void* __real_dlopen(const char*,int);
extern "C" void* __wrap_dlopen(const char* path,int flags){
    assert(std::strcmp(path,"/usr/local/lib/libmodel-rpc-client.so")==0);
    return __real_dlopen(fakeLibrary,flags);
}
static bool resources(std::string& value){value="host-only-idle";return true;}
static std::vector<lomodelapi::Argument> arguments(){return {{0,"1000"},{1,"9"},{2,"HDMI1"},{3,"1"}};}
static SubmitResult submit(Rpc& rpc,const native_source::Admission& admit=[](const Snapshot&){return true;},
                           const native_source::Validate& validate=[](const Snapshot&){return true;}){
    return rpc.submit(1,10,arguments(),validate,admit);
}
// Compatibility assertion helper for the original transport cases, not an IO API.
static bool send(Rpc& rpc,const std::vector<lomodelapi::Argument>& args,unsigned& request){
    const auto result=rpc.submit(1,10,args,[](const Snapshot&){return true;},[](const Snapshot&){return true;});
    if(result.attempted)request=result.request;
    return result.status==SubmitResult::Submitted;
}
static void refused(Rpc& rpc){
    unsigned request=99;native_source::Snapshot snapshot;std::deque<Rpc::Event> events;
    assert(!rpc.healthy());assert(!rpc.read(1,10,snapshot));assert(!send(rpc,arguments(),request));assert(!rpc.drain(events));assert(events.empty());
}
static void repeated_revocation(){
    struct Counted final : NativeModelBorrowedRoot::Attachment {
        unsigned calls=0;
        void retire(const NativeModelBorrowedRoot::Abi&) override {++calls;}
    };
    NativeModelBorrowedRoot lease(std::make_shared<std::recursive_mutex>());
    auto attachment=std::make_shared<Counted>();
    {std::lock_guard<std::recursive_mutex> lock(*lease.gate);lease.retain(attachment);}
    lease.revoke();lease.revoke();assert(lease.revoked&&lease.invalid&&attachment->calls==1);
}
static void borrowed_lifetime(bool ownerFirst){
    std::unique_ptr<NativeModelService> owner(new NativeModelService(nullptr));assert(owner->healthy());
    std::unique_ptr<Rpc> rpc(new Rpc(*owner,resources));assert(rpc->healthy());
    assert(fake_creates()==1&&fake_destroys()==0&&fake_connections()==8);
    native_source::Snapshot snapshot;assert(rpc->read(1,10,snapshot));assert(snapshot.input=="HDMI3"&&snapshot.inputs.size()==8);
    unsigned request=0;assert(send(*rpc,arguments(),request)&&request==17);
    std::deque<Rpc::Event> events;assert(rpc->drain(events)&&events.size()==1&&events[0].kind==Rpc::Event::Result);
    if(ownerFirst){
        owner.reset();assert(fake_connections()==0&&fake_destroys()==1);refused(*rpc);
        const int before=fake_disconnects();rpc->retire();rpc->retire();fake_late_callbacks();refused(*rpc);rpc.reset();assert(fake_disconnects()==before);
    }else{
        rpc->retire();rpc->retire();refused(*rpc);assert(fake_connections()==3&&fake_destroys()==0);rpc.reset();fake_late_callbacks();
        assert(owner->healthy());owner.reset();assert(fake_destroys()==1);
    }
    // Root destruction is deliberately NOT the callback reclamation barrier.
    std::thread late([]{for(int i=0;i<100;++i)fake_late_callbacks();});late.join();
    assert(fake_creates()==1&&fake_destroys()==1&&fake_connections()==0&&fake_overlaps()==0);
    repeated_revocation();
}
static void attachment_failure(int mode){
    NativeModelService owner(nullptr);fake_fail_connect(mode==4?4:6,mode);
    {Rpc rpc(owner,resources);refused(rpc);assert(fake_connections()==3);}
    fake_late_callbacks();assert(fake_connections()==3&&fake_creates()==1&&fake_destroys()==0);
}
static void invalidation(int mode){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);assert(rpc.healthy());
    if(mode==0)fake_emit(3,1); // source observer invalidation
    if(mode==1)fake_emit(0,1); // owner invalidation also closes the borrowed lease
    if(mode==2)fake_emit(3,2); // oversized string
    if(mode==3)fake_emit(7,2); // oversized action result
    if(mode==4)for(int i=0;i<65;++i)fake_emit(3,0); // bounded queue overflow
    refused(rpc);assert(fake_invocations()==0);rpc.retire();assert(fake_connections()==3);
}
static void callback_race(){
    std::unique_ptr<NativeModelService> owner(new NativeModelService(nullptr));
    std::unique_ptr<Rpc> rpc(new Rpc(*owner,resources));
    std::atomic<bool> running{true};std::promise<void> started;
    auto callbacks=std::async(std::launch::async,[&]{started.set_value();while(running.load())fake_late_callbacks();});
    started.get_future().wait();rpc.reset();owner.reset();running=false;callbacks.get();
    fake_late_callbacks();assert(fake_connections()==0&&fake_destroys()==1);
}
static void read_races(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);native_source::Snapshot snapshot;snapshot.input="unchanged-output";
    fake_read_event(1);assert(!rpc.read(1,10,snapshot)&&snapshot.input=="unchanged-output");
    assert(rpc.read(1,11,snapshot)&&snapshot.input_revision>0&&snapshot.observed_input=="HDMI1");
    std::deque<Rpc::Event> events;assert(rpc.drain(events)&&events.size()==1);
    fake_read_event(2);assert(!rpc.read(1,12,snapshot));refused(rpc);
}
static void unsupported_mutations(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);unsigned request=99;
    auto deny=[&](std::vector<lomodelapi::Argument> args){assert(!send(rpc,args,request)&&request==99&&fake_invocations()==0);};
    deny({});auto a=arguments();a.push_back({4,"{\"ExitBy\":\"exitKey\"}"});deny(a);
    for(const char* type:{"4","0","9x"}){a=arguments();a[1].value=type;deny(a);}
    for(const char* target:{"source:HDMI1","HDMI9","browser","hdmi1"}){a=arguments();a[2].value=target;deny(a);}
    for(const char* timestamp:{"","0","01","-1","1x","9007199254740992","18446744073709551616"}){a=arguments();a[0].value=timestamp;deny(a);}
    a=arguments();a[3].value="0";deny(a);a=arguments();a[0].reserved_type=1;deny(a);
    a=arguments();a[0].reserved_flags=1;deny(a);a=arguments();a[2].index=1;deny(a);
    assert(send(rpc,arguments(),request)&&fake_invocations()==1); // Recipe only, NOT permission/settlement.
}
static void serialization(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);NativeSettingsRpc settings(owner);
    auto reads=std::async(std::launch::async,[&]{for(int i=0;i<100;++i){native_source::Snapshot s;assert(rpc.read(1,10,s));}});
    auto ownerCalls=std::async(std::launch::async,[&]{for(int i=0;i<100;++i)owner.policy();});
    auto settingsCalls=std::async(std::launch::async,[&]{for(int i=0;i<100;++i){native_settings::Snapshot s;assert(settings.read(native_settings::Contract::NetworkStatus,s));}});
    reads.get();ownerCalls.get();settingsCalls.get();assert(fake_overlaps()==0&&fake_connections()==8);
    // Deterministic blocked-call proof, not just a stress-test scheduling hope.
    fake_block_invoke();auto invoke=std::async(std::launch::async,[&]{unsigned request;return send(rpc,arguments(),request);});fake_wait_invoke();
    std::promise<void> started;auto other=std::async(std::launch::async,[&]{started.set_value();return owner.policy();});started.get_future().wait();
    assert(other.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout);
    fake_release_invoke();assert(invoke.get());other.get();assert(fake_overlaps()==0);
}
static void revoke_during_call(){
    std::unique_ptr<NativeModelService> owner(new NativeModelService(nullptr));Rpc rpc(*owner,resources);
    fake_block_invoke();auto invoke=std::async(std::launch::async,[&]{return submit(rpc);});fake_wait_invoke();
    std::promise<void> started;auto teardown=std::async(std::launch::async,[&]{started.set_value();owner.reset();});started.get_future().wait();
    assert(teardown.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout);assert(fake_destroys()==0&&fake_connections()==8);
    fake_release_invoke();const auto result=invoke.get();
    assert(result.status==SubmitResult::Uncertain&&result.attempted&&fake_invocations()==1);
    teardown.get();refused(rpc);rpc.retire();rpc.retire();fake_late_callbacks();
    assert(fake_destroys()==1&&fake_connections()==0&&fake_overlaps()==0);
}
static std::atomic<bool> finalOwnerAvailable{true};
static void lose_owner(){finalOwnerAvailable=false;}
static void final_getter_owner_loss(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);unsigned admissions=0;
    fake_last_getter_hook(lose_owner);
    const auto result=submit(rpc,[&](const Snapshot& s){
        ++admissions;assert(!s.resources.empty());fake_forbid_reads(true);
        return finalOwnerAvailable.load();
    });
    fake_forbid_reads(false);fake_last_getter_hook(nullptr);
    assert(admissions==1&&result.status==SubmitResult::Rejected&&!result.attempted&&fake_invocations()==0);
}
static void admission_invalidation(int kind){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);unsigned reservations=0;
    const auto result=submit(rpc,[&](const Snapshot&){
        ++reservations;fake_forbid_reads(true);
        if(kind==0)fake_emit(3,0); // Revision changed during reservation.
        if(kind==1)fake_emit(3,1);
        if(kind==2)fake_emit(0,1);
        if(kind==3)throw std::runtime_error("reservation outcome unavailable");
        if(kind==4)rpc.retire(); // Reentrant retirement: no disconnect until unwind.
        return true;
    });
    fake_forbid_reads(false);
    assert(reservations==1&&result.status==SubmitResult::Uncertain&&!result.attempted&&fake_invocations()==0);
    const auto retry=submit(rpc);assert(retry.status==SubmitResult::Uncertain&&!retry.attempted);
    assert(fake_connections()==(kind==4?3:8));
}
static void preadmission_shutdown(){
    std::unique_ptr<NativeModelService> owner(new NativeModelService(nullptr));Rpc rpc(*owner,resources);
    unsigned admissions=0;fake_block_getter();
    auto transaction=std::async(std::launch::async,[&]{return submit(rpc,[&](const Snapshot&){++admissions;return true;});});
    fake_wait_getter();std::promise<void> started;
    auto teardown=std::async(std::launch::async,[&]{started.set_value();owner.reset();});started.get_future().wait();
    assert(teardown.wait_for(std::chrono::milliseconds(50))==std::future_status::timeout);
    assert(fake_connections()>0&&fake_destroys()==0);fake_release_getter();
    const auto result=transaction.get();teardown.get();
    assert(result.status==SubmitResult::Rejected&&!result.attempted&&admissions==0&&fake_invocations()==0);
    assert(fake_connections()==0&&fake_destroys()==1&&fake_overlaps()==0);
    // Direct lease regression gives a positive, non-timing-dependent publication
    // witness while another thread holds the gate (same primitive as destructor).
    NativeModelBorrowedRoot lease(std::make_shared<std::recursive_mutex>());
    std::unique_lock<std::recursive_mutex> lock(*lease.gate);
    auto revoked=std::async(std::launch::async,[&]{lease.revoke();});
    while(!lease.invalid.load())std::this_thread::yield();
    assert(revoked.wait_for(std::chrono::milliseconds(10))==std::future_status::timeout);
    lock.unlock();revoked.get();assert(lease.revoked);
}
static void attempted_failure(int kind){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);fake_invoke_mode(kind);
    const auto result=submit(rpc,[](const Snapshot&){fake_forbid_reads(true);return true;});
    fake_forbid_reads(false);
    assert(result.status==SubmitResult::Uncertain&&result.attempted&&fake_invocations()==1);
    assert(submit(rpc).status==SubmitResult::Uncertain&&fake_invocations()==1);
    refused(rpc);
}
static void duplicate_request(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);
    assert(submit(rpc).status==SubmitResult::Submitted);
    const auto result=submit(rpc,[](const Snapshot&){fake_forbid_reads(true);return true;});fake_forbid_reads(false);
    assert(result.status==SubmitResult::Uncertain&&result.attempted&&result.request==17&&fake_invocations()==2);
    assert(submit(rpc).status==SubmitResult::Uncertain&&fake_invocations()==2);
}
static Rpc* reentrantRpc=nullptr;
static void reenter_invoke(){
    Snapshot snapshot;const int before=fake_reads();
    assert(!reentrantRpc->read(1,10,snapshot));
    assert(submit(*reentrantRpc).status==SubmitResult::Rejected);
    reentrantRpc->retire();assert(fake_connections()==8&&fake_reads()==before);
}
static void reentrancy(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);
    const auto admitted=submit(rpc,[&](const Snapshot&){
        const int before=fake_reads();Snapshot snapshot;std::deque<Rpc::Event> events;
        fake_forbid_reads(true);
        assert(!rpc.read(1,10,snapshot));assert(!rpc.drain(events));
        assert(submit(rpc).status==SubmitResult::Rejected&&fake_reads()==before);
        return true;
    });
    fake_forbid_reads(false);assert(admitted.status==SubmitResult::Submitted&&fake_invocations()==1);
    reentrantRpc=&rpc;fake_invoke_hook(reenter_invoke);
    const auto result=submit(rpc);fake_invoke_hook(nullptr);reentrantRpc=nullptr;
    assert(result.status==SubmitResult::Uncertain&&result.attempted&&fake_invocations()==2);
    assert(fake_connections()==3&&fake_overlaps()==0);
}
static void model_transport_transaction(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);native_source::Model model(rpc);Snapshot baseline;
    assert(model.prepare(1,"source:HDMI1",10)&&model.baseline(1,10,baseline));
    fake_last_getter_hook(lose_owner);
    auto result=model.submit(1,1000,10,[](const Snapshot&){return finalOwnerAvailable.load();});
    assert(result.status==SubmitResult::Rejected&&fake_invocations()==0&&!model.recovery_required());
    fake_last_getter_hook(nullptr);fake_invoke_mode(1);
    result=model.submit(1,1001,11,[](const Snapshot&){fake_forbid_reads(true);return true;});fake_forbid_reads(false);
    assert(result.status==SubmitResult::Uncertain&&result.attempted&&fake_invocations()==1&&model.recovery_required());
    assert(model.submit(1,1002,12,[](const Snapshot&){return true;}).status==SubmitResult::Uncertain);
    assert(!model.prepare(2,"source:HDMI1",12)&&fake_invocations()==1);
}
static void transaction_serialization(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);NativeSettingsRpc settings(owner);
    fake_block_getter();auto transaction=std::async(std::launch::async,[&]{return submit(rpc,[](const Snapshot&){
        // No competing worker can enter vendor code between read and invoke.
        fake_forbid_reads(true);fake_block_invoke();return true;
    });});
    fake_wait_getter();std::promise<void> started;
    auto competing=std::async(std::launch::async,[&]{started.set_value();native_settings::Snapshot s;return settings.read(native_settings::Contract::NetworkStatus,s);});
    started.get_future().wait();assert(competing.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout);
    fake_release_getter();fake_wait_invoke();
    assert(competing.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout);
    fake_forbid_reads(false);fake_release_invoke();
    assert(transaction.get().status==SubmitResult::Submitted);assert(competing.get());assert(fake_overlaps()==0);
}
static void optional_hdr_policy(){
    NativeModelService owner(nullptr);Rpc rpc(owner,resources);
    fake_hdr_policy(false,1);
    native_source::Snapshot snapshot;
    assert(rpc.read(1,10,snapshot)&&snapshot.player==0&&snapshot.permanent_shift==0);
    native_source::Model model(rpc);
    assert(model.prepare(1,"source:HDMI1",11));
    fake_hdr_policy(true,1);
    assert(rpc.read(1,12,snapshot)&&snapshot.player==1&&snapshot.permanent_shift==1);
    native_source::Model rejected(rpc);
    assert(!rejected.prepare(1,"source:HDMI1",13));
    fake_hdr_policy(true,0);
    assert(rpc.read(1,14,snapshot)&&snapshot.player==0&&snapshot.permanent_shift==0);
}
int main(int argc,char** argv){
    assert(argc==3);fakeLibrary=argv[1];const std::string test=argv[2];
    if(test=="adapter-first")borrowed_lifetime(false);
    else if(test=="owner-first")borrowed_lifetime(true);
    else if(test.compare(0,5,"fail-")==0)attachment_failure(std::stoi(test.substr(5)));
    else if(test.compare(0,8,"invalid-")==0)invalidation(std::stoi(test.substr(8)));
    else if(test=="callback-race")callback_race();
    else if(test=="read-races")read_races();
    else if(test=="unsupported")unsupported_mutations();
    else if(test=="serialization")serialization();
    else if(test=="revoke-inflight")revoke_during_call();
    else if(test=="final-getter-owner-loss")final_getter_owner_loss();
    else if(test.compare(0,10,"admission-")==0)admission_invalidation(std::stoi(test.substr(10)));
    else if(test=="preadmission-shutdown")preadmission_shutdown();
    else if(test.compare(0,10,"attempted-")==0)attempted_failure(std::stoi(test.substr(10)));
    else if(test=="duplicate-request")duplicate_request();
    else if(test=="reentrancy")reentrancy();
    else if(test=="transaction-serialization")transaction_serialization();
    else if(test=="model-transport-transaction")model_transport_transaction();
    else if(test=="optional-hdr-policy")optional_hdr_policy();
    else assert(false);
    std::cout<<"native_source_rpc: "<<test<<" passed (host fake DSO only)\n";
}
