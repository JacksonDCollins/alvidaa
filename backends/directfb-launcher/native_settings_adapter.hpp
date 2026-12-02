// SPDX-License-Identifier: MIT
#pragma once
#include "native_settings_contracts.hpp"
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace native_settings {
// Trusted parent configuration, not UI/JSON/command metadata. Neither fact has
// been qualified for this shared RPC root on target; production defaults OFF.
struct RpcQualification {
    bool serializedWorkerReads=false;
    bool legacyScalarObservedWrites=false;
    bool pictureSoundScalarObservedWrites=false;
};
inline uint64_t settingsMonotonicMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}

// A single worker owns RPC execution; callbacks only manipulate bounded cached
// state. Transport is NativeSettingsRpc in production, the same ABI fake in tests.
// Persistent workflows have NO enabling flag until recovery/verdict contracts
// exist. In particular there is no grant-issuance or saved-secret read path.
template<class Transport> class NativeSettingsAdapter {
    struct Cache {Snapshot snapshot;uint64_t epoch=0;unsigned source=0;bool policy=false,wanted=false;};
    Transport& rpc_;const RpcQualification qualification_;
    std::mutex mutex_;std::condition_variable wake_;std::thread worker_;
    std::array<Cache,unsigned(Contract::Count)> cache_;
    bool stop_=false,ready_=false,owned_=false,pending_=false,cancel_=false,mutated_=false,inFlight_=false,rollbackSent_=false,terminal_=false;
    uint64_t epoch_=0,lease_=0,revision_=0,lastGeneration_=0,lastSequence_=0,operationEpoch_=0,capabilityExpires_=0,readbackDeadline_=0;
    unsigned operationSource_=0;Request request_;Snapshot before_,verified_;Completion completion_;
    int setterStatus_=0;bool hasVerified_=false;
    bool actionPending_=false;typename Transport::Tag actionTag_;
    static bool legacy(Contract id){const auto* d=descriptor(id);return d&&d->legacy>=0;}
    bool writableContract(Contract id)const{return (legacy(id)&&qualification_.legacyScalarObservedWrites)||(pictureSoundScalar(id)&&qualification_.pictureSoundScalarObservedWrites);}
    bool owner(uint64_t epoch){std::lock_guard<std::mutex> l(mutex_);return owned_&&epoch_==epoch&&lease_>settingsMonotonicMs();}
    void finish(Result result){std::lock_guard<std::mutex> l(mutex_);if(inFlight_||(result==Result::Succeeded&&cancel_))return;completion_.generation=request_.generation;completion_.sequence=request_.sequence;completion_.result=result;completion_.setterStatus=setterStatus_;completion_.settled=true;terminal_=true;mutated_=false;}
    void refresh(Contract id){
        uint64_t epoch;{std::lock_guard<std::mutex> l(mutex_);epoch=epoch_;}
        Snapshot value;unsigned source=0;
        const bool available=rpc_.read(id,value),allowed=available&&rpc_.policy(),sourceOk=rpc_.ownership(source);
        std::lock_guard<std::mutex> l(mutex_);Cache& c=cache_[unsigned(id)];
        if(!available||!sourceOk||!owned_||epoch!=epoch_||lease_<=settingsMonotonicMs()){c.snapshot=Snapshot();return;}
        const bool same=c.snapshot.available&&c.epoch==epoch&&c.source==source&&c.policy==allowed&&
            c.snapshot.value==value.value&&c.snapshot.minimum==value.minimum&&c.snapshot.maximum==value.maximum&&
            c.snapshot.choices==value.choices;
        if(!same&&revision_==UINT64_MAX){c.snapshot=Snapshot();return;}
        value.revision=same?c.snapshot.revision:++revision_;
        value.expires=settingsMonotonicMs()+1000;
        value.qualified=writableContract(id)&&allowed&&scalarDomain(id,value,value.value);
        c.snapshot=value;c.epoch=epoch;c.source=source;c.policy=allowed;
    }
    void operation(){
        Request r;Snapshot prior;bool cancel,mutated,rollbackSent;uint64_t epoch,expires;unsigned source;
        {std::lock_guard<std::mutex> l(mutex_);if(!pending_||terminal_)return;r=request_;prior=before_;cancel=cancel_;mutated=mutated_;rollbackSent=rollbackSent_;epoch=operationEpoch_;expires=capabilityExpires_;source=operationSource_;}
        if(cancel&&!mutated){finish(Result::Cancelled);return;}
        if(!owner(epoch)){if(!mutated)finish(Result::Rejected);return;} // forced loss after write quarantines
        unsigned observedSource=0;Snapshot fresh;
        if(!rpc_.ownership(observedSource)||observedSource!=source||!rpc_.policy()||!rpc_.read(r.id,fresh)){
            if(!mutated)finish(Result::Rejected);
            return;
        }
        if(!owner(epoch))return;
        if(mutated){
            // This is observed state, not proof of causation. Qualification must
            // establish readback ordering and absence of later setter effects.
            if(actionPending_){
                typename Transport::Observation ev;
                while(rpc_.pollAction(actionTag_,ev)){
                    rpc_.releaseAction();actionPending_=false;
                    if(ev.error){
                        {std::lock_guard<std::mutex> l(mutex_);setterStatus_=ev.code?ev.code:-1;}
                        finish(Result::Failed);return;
                    }
                    break;
                }
            }
            const int desired=rollbackSent?prior.value:r.value;
            // Stock bar for admitted Picture/Sound scalars: a getter after the setter
            // or action must return the requested value within the bounded readback window.
            if(fresh.value!=desired){
                if(writableContract(r.id)&&settingsMonotonicMs()>=readbackDeadline_){
                    if(actionPending_){rpc_.releaseAction();actionPending_=false;}
                    finish(Result::Failed);
                }
                return;
            }
            if(actionPending_){rpc_.releaseAction();actionPending_=false;}
            if(!cancel||rollbackSent){
                unsigned finalSource=0;
                if(owner(epoch)&&rpc_.ownership(finalSource)&&finalSource==source&&rpc_.policy()){
                    {std::lock_guard<std::mutex> l(mutex_);verified_=fresh;verified_.available=true;hasVerified_=!cancel;}
                    finish(cancel?Result::Cancelled:Result::Succeeded);
                }
                return;
            }
            // Do not mistake an old baseline sample for cancellation while an
            // apply may still be in flight. Observe apply first, send exactly
            // one restore, then separately observe restoration.
            r.value=prior.value;
        }else {
            if(actionPending_){rpc_.releaseAction();actionPending_=false;}
            if(expires<=settingsMonotonicMs()||fresh.value!=prior.value||fresh.minimum!=prior.minimum||fresh.maximum!=prior.maximum||fresh.choices!=prior.choices){finish(Result::Rejected);return;}
            if(r.value==prior.value){finish(Result::Succeeded);return;}
        }
        fresh.available=true;fresh.qualified=true;fresh.revision=r.revision;fresh.expires=settingsMonotonicMs()+1000;
        std::vector<Step> plan;
        if(!validateRequest(r,fresh,settingsMonotonicMs())||!recipe(r,plan,&fresh)||plan.size()!=1){if(!mutated)finish(Result::Rejected);return;}
        const bool isAction=plan[0].type==StepType::Action;
        {std::lock_guard<std::mutex> l(mutex_);if(!owned_||epoch_!=epoch||lease_<=settingsMonotonicMs())return;if(cancel_&&!mutated)return;}
        unsigned finalSource=0;
        if(!rpc_.ownership(finalSource)||finalSource!=source||!rpc_.policy()||!owner(epoch)){if(!mutated)finish(Result::Rejected);return;}
        typename Transport::Tag tag;tag.generation=r.generation;tag.sequence=r.sequence;tag.stage=0;
        bool admitted=false;
        const auto admit=[&](){
            // Transport holds its RPC gate and has acquired the access object.
            // Never hold the UI state mutex while consulting vendor state.
            unsigned currentSource=0;
            if(!rpc_.ownership(currentSource)||currentSource!=source||!rpc_.policy())return false;
            std::lock_guard<std::mutex> l(mutex_);const uint64_t now=settingsMonotonicMs();
            if(!pending_||terminal_||inFlight_||!owned_||epoch_!=epoch||operationEpoch_!=epoch||lease_<=now||
               request_.generation!=r.generation||request_.sequence!=r.sequence||request_.id!=r.id||request_.revision!=r.revision||
               mutated_!=mutated||(!mutated&&(cancel_||capabilityExpires_<=now))||
               (mutated&&(!cancel_||rollbackSent_)))return false;
            // This reservation is the mutation boundary. Revocation can return
            // immediately, but cannot acknowledge quiescence after this point.
            admitted=true;inFlight_=true;mutated_=true;
            if(mutated)rollbackSent_=true;
            return true;
        };
        bool sent=false;int status=0;
        try {sent=rpc_.execute(r,fresh,settingsMonotonicMs(),0,tag,admit,&status);}
        catch(...) {std::lock_guard<std::mutex> l(mutex_);inFlight_=false;throw;}
        if(sent&&isAction){actionPending_=true;actionTag_=tag;}
        {std::lock_guard<std::mutex> l(mutex_);inFlight_=false;setterStatus_=status;readbackDeadline_=settingsMonotonicMs()+(isAction?2500:1500);}
        // An exception stays uncertain (worker stops, close keeps refusing).
        // A returned non-zero numeric setter status on an admitted scalar is the
        // stock failure bar: settled Failed, previous value is shown again.
        if(!sent&&admitted&&status!=0&&writableContract(r.id))finish(Result::Failed);
        else if(!sent&&!admitted&&!mutated)finish(Result::Rejected);
    }
    void run(){
        try {
            if(!rpc_.initializeWorker())return;
            {std::lock_guard<std::mutex> l(mutex_);ready_=true;}
            for(;;){
                int readId=-1;
                {std::unique_lock<std::mutex> l(mutex_);wake_.wait_for(l,std::chrono::milliseconds(20));if(stop_)return;
                 for(unsigned i=0;i<cache_.size();++i)if(cache_[i].wanted){readId=int(i);cache_[i].wanted=false;break;}}
                operation();if(readId>=0)refresh(Contract(readId));
            }
        } catch(...) {
            // No exception content, request data, PIN or password is logged.
            // Uncertain accepted work stays pending and close continues refusing.
            std::lock_guard<std::mutex> l(mutex_);ready_=false;
        }
    }
public:
    NativeSettingsAdapter(Transport& rpc,RpcQualification q=RpcQualification()):rpc_(rpc),qualification_(q){if(q.serializedWorkerReads)worker_=std::thread(&NativeSettingsAdapter::run,this);}
    ~NativeSettingsAdapter(){
        // Owner must obtain successful UI close before destruction. This join is
        // not cancellation/recovery and is never used from render polling.
        {std::lock_guard<std::mutex> l(mutex_);stop_=true;}wake_.notify_one();if(worker_.joinable())worker_.join();
    }
    NativeSettingsAdapter(const NativeSettingsAdapter&)=delete;NativeSettingsAdapter& operator=(const NativeSettingsAdapter&)=delete;
    bool enabled()const{return qualification_.serializedWorkerReads;}
    // UI-thread capability snapshot; worker never reads Session/Application/UI.
    // A loss increments the local epoch; an old request cannot regain authority.
    // False means admitted/uncertain mutation is NOT quiescent. Ignoring the
    // result means only revocation was requested, never settlement. True on
    // revocation acknowledges no outstanding mutation and blocks new admission
    // until a newer epoch is explicitly granted. This never waits on RPC.
    bool ownership(bool owned,uint64_t epoch){
        std::lock_guard<std::mutex> l(mutex_);
        if(!owned||epoch!=epoch_){for(auto& c:cache_)c.snapshot=Snapshot();}
        // A revoked epoch may never be resurrected, even by a caller mistake.
        if(owned&&(epoch<epoch_||(!owned_&&epoch<=epoch_)))owned=false;
        owned_=owned;if(epoch>epoch_)epoch_=epoch;lease_=owned?settingsMonotonicMs()+500:0;
        wake_.notify_one();return !inFlight_&&!mutated_;
    }
    bool read(Contract id,Snapshot& out){
        out=Snapshot();unsigned i=unsigned(id);if(i>=cache_.size())return false;
        std::lock_guard<std::mutex> l(mutex_);if(!ready_||!owned_||lease_<=settingsMonotonicMs())return false;
        Cache& c=cache_[i];if(c.snapshot.expires<=settingsMonotonicMs()+500){c.wanted=true;wake_.notify_one();}
        if(c.snapshot.expires<=settingsMonotonicMs())return false;
        out=c.snapshot;return out.available;
    }
    bool submit(const Request& r,bool physical){
        // Reject secrets before copying ANY request fields; all secret/grant
        // workflows are unsupported until authoritative vendor contracts exist.
        if(!physical||!writableContract(r.id)||r.secretSize||r.target.size()>160||
           !r.network.ssid.empty()||!r.network.bssid.empty()||!r.network.address.empty()||!r.network.mask.empty()||!r.network.gateway.empty()||!r.network.dns1.empty()||!r.network.dns2.empty())return false;
        std::lock_guard<std::mutex> l(mutex_);const uint64_t now=settingsMonotonicMs();
        if(!ready_||!owned_||lease_<=now||pending_||r.generation<lastGeneration_||(r.generation==lastGeneration_&&r.sequence<=lastSequence_))return false;
        Cache& c=cache_[unsigned(r.id)];std::vector<Step> steps;
        if(c.epoch!=epoch_||!validateRequest(r,c.snapshot,now)||!recipe(r,steps,&c.snapshot))return false;
        // Only fixed scalar fields are retained, not a caller's borrowed secret.
        request_=Request();request_.id=r.id;request_.generation=r.generation;request_.sequence=r.sequence;request_.revision=r.revision;request_.value=r.value;
        before_=c.snapshot;operationEpoch_=epoch_;operationSource_=c.source;capabilityExpires_=now+250;
        lastGeneration_=r.generation;lastSequence_=r.sequence;pending_=true;terminal_=cancel_=mutated_=rollbackSent_=hasVerified_=false;setterStatus_=0;completion_=Completion();wake_.notify_one();return true;
    }
    bool poll(uint64_t generation,uint64_t sequence,Completion& out){
        std::lock_guard<std::mutex> l(mutex_);if(!pending_||generation!=request_.generation||sequence!=request_.sequence||!terminal_)return false;
        out=completion_;pending_=false;Cache& c=cache_[unsigned(request_.id)];
        // Keep the verified post-setter getter result so the UI shows the read
        // value at once; any other terminal result forces a fresh read.
        if(completion_.result==Result::Succeeded&&hasVerified_&&owned_&&c.epoch==epoch_&&revision_!=UINT64_MAX){
            Snapshot v=verified_;v.revision=++revision_;v.expires=settingsMonotonicMs()+1000;
            v.qualified=writableContract(request_.id)&&c.policy&&scalarDomain(request_.id,v,v.value);c.snapshot=v;
        }else c.snapshot=Snapshot();
        hasVerified_=false;return true;
    }
    bool cancel(uint64_t generation,uint64_t sequence){
        std::lock_guard<std::mutex> l(mutex_);
        if(!pending_)return generation==lastGeneration_&&sequence==lastSequence_&&completion_.settled&&completion_.result!=Result::Succeeded;
        if(generation!=request_.generation||sequence!=request_.sequence)return false;
        if(terminal_){
            if(completion_.result==Result::Succeeded)return false; // poll the truthful applied result
            pending_=false;cache_[unsigned(request_.id)].snapshot=Snapshot();return completion_.settled;
        }
        cancel_=true;wake_.notify_one();return false;
    }
    // No grant can be issued while PIN verification is unqualified; revocation
    // is synchronously idempotent, and pairing never accepts a guessed verdict.
    void revoke(uint64_t){}
    bool pairChoice(uint64_t,uint64_t,uint64_t,bool){return false;}
    // Physical confirmation is scoped to this UI callback, never a worker read.
    // Receives the requested contract so a key gate can be scoped to legacy rows.
    typedef bool (*PhysicalCheck)(void*,Contract);
private:
    PhysicalCheck physical_=nullptr;void* physicalContext_=nullptr;
public:
    Adapter callbacks(PhysicalCheck physical,void* context){
        physical_=physical;physicalContext_=context;Adapter a;a.context=this;
        a.read=[](void* p,Contract id,Snapshot& s){try{return static_cast<NativeSettingsAdapter*>(p)->read(id,s);}catch(...){return false;}};
        a.submit=[](void* p,const Request& r){auto& self=*static_cast<NativeSettingsAdapter*>(p);try{return self.submit(r,self.physical_&&self.physical_(self.physicalContext_,r.id));}catch(...){return false;}};
        a.poll=[](void* p,uint64_t g,uint64_t s,Completion& c){return static_cast<NativeSettingsAdapter*>(p)->poll(g,s,c);};
        a.cancel=[](void* p,uint64_t g,uint64_t s){return static_cast<NativeSettingsAdapter*>(p)->cancel(g,s);};
        a.revoke=[](void* p,uint64_t token){static_cast<NativeSettingsAdapter*>(p)->revoke(token);};
        a.pairChoice=[](void*,uint64_t,uint64_t,uint64_t,bool){return false;};return a;
    }
};
}
