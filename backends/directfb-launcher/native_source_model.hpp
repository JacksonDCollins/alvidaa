// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native_source_contract.hpp"
#include <set>
#include <utility>

namespace native_source {
template<class Session> class Supervisor;
// Evidence adapter only. NativeSession owns release, activation and readmission.
// Stock VIDAA bar: admit from fresh policy reads, send the SDK normal-start
// request, accept a later current-source read equal to the target. No
// acknowledgement, resource-grant, hardware-completion or release receipt.
class Model {
    IO& io_;
    Snapshot baseline_,active_;
    Submission submission_;
    SubmitResult submit_result_;
    bool submitting_=false;
    std::set<unsigned> requests_;
    unsigned generation_=0;
    uint64_t last_timestamp_=0,last_snapshot_revision_=0;
    std::string target_;
    bool prepared_=false,baselined_=false,submitted_=false,activated_=false,finished_=true;
    bool read(unsigned generation,uint64_t now,Snapshot& out) {
        return io_.read(generation,now,out)&&valid_snapshot(generation,now,out);
    }
    bool valid_snapshot(unsigned generation,uint64_t now,const Snapshot& out) {
        if(out.generation!=generation||out.captured_ms!=now||
           out.revision<last_snapshot_revision_||out.input_revision>out.revision||!safe(out))return false;
        last_snapshot_revision_=out.revision;return true;
    }
    static bool safe(const Snapshot& s) {
        // Never emulate consent, PIN, timeshift dialogs or resource-release
        // overrides. Any parental/hotel mode refuses every switch. The current
        // input itself may be any value (for example an app/OTT state).
        if(s.parental!=0||s.hotel!=0||s.consent!=1||s.eula!=1||s.player!=0||s.permanent_shift!=0||
           (s.release_supported&&s.release_request!=0)||s.resources.empty()||
           s.inputs.empty()||s.inputs.size()%4||s.inputs.size()>128)return false;
        std::set<std::string> ids;
        for(size_t i=0;i<s.inputs.size();i+=4)
            if(s.inputs[i].empty()||!ids.insert(s.inputs[i]).second)return false;
        return true;
    }
    bool target_allowed(const Snapshot& s) const {
        bool found=false;
        for(size_t i=0;i<s.inputs.size();i+=4)if(s.inputs[i]==target_)found=true;
        // Unknown lock encodings fail closed, even with captured mode zero.
        auto unlocked=[&](const std::string& list){
            if(list.empty())return true;
            size_t pos=0;
            while(pos<list.size()){
                const auto end=list.find(',',pos);const auto id=list.substr(pos,end==std::string::npos?end:end-pos);
                if(!physical(id)||id==target_)return false;
                if(end==std::string::npos)return true;
                pos=end+1;if(pos==list.size())return false;
            }
            return false;
        };
        return found&&unlocked(s.parental_sources)&&unlocked(s.hotel_sources);
    }
    static bool unchanged(const Snapshot& a,const Snapshot& b) {
        return a.revision==b.revision&&a.input==b.input&&a.path==b.path&&a.app==b.app&&a.status==b.status&&
            a.inputs==b.inputs&&a.parental_sources==b.parental_sources&&a.hotel_sources==b.hotel_sources&&
            a.resources==b.resources&&a.release_supported==b.release_supported;
    }
public:
    explicit Model(IO& io):io_(io){}
    const std::string& target() const {return target_;}
    const Submission& submission() const {return submission_;}
    const SubmitResult& submit_result() const {return submit_result_;}
    const Snapshot& active_snapshot() const {return active_;}
    bool activated() const {return activated_&&!finished_;}
    bool recovery_required() const {return submit_result_.status==SubmitResult::Uncertain;}
    void require_recovery() {
        if(!finished_&&submit_result_.status!=SubmitResult::Rejected)submit_result_.status=SubmitResult::Uncertain;
    }
    // Fresh admission before the shared session releases graphics. Selecting
    // the input that is already current is allowed, as in stock.
    bool prepare(unsigned generation,const std::string& selection,uint64_t now) {
        // A refused/abandoned admission sent nothing; the same generation may retry.
        if(submitting_||recovery_required()||!finished_||!generation||generation<generation_||
           (generation==generation_&&submitted_))return false;
        const auto id=source_id(selection);if(id.empty())return false;
        generation_=generation;target_=id;finished_=false;submit_result_=SubmitResult();
        prepared_=baselined_=submitted_=activated_=false;
        Snapshot s;
        prepared_=read(generation,now,s)&&target_allowed(s);
        if(prepared_)baseline_=s;
        else finished_=true; // Nothing was reserved; a later generation may prepare.
        return prepared_;
    }
    // Fresh re-admission after local graphics release; source state may have
    // moved while the window was closing, so this is the submission baseline.
    bool baseline(unsigned generation,uint64_t now,Snapshot& s) {
        if(!prepared_||baselined_||generation!=generation_||!read(generation,now,s)||!target_allowed(s))return false;
        baseline_=s;baselined_=true;return true;
    }
    SubmitResult submit(unsigned generation,uint64_t timestamp,uint64_t now,const Admission& admit) {
        if(recovery_required())return submit_result_; // Never erase an unsettled reservation.
        if(submitting_||!baselined_||submitted_||generation!=generation_||timestamp<=last_timestamp_||
           timestamp>9007199254740991ULL||requests_.size()>=64||!admit)return {};
        struct Guard {bool& value;explicit Guard(bool& v):value(v){value=true;}~Guard(){value=false;}} guard(submitting_);
        // Exact non-OTT SDK normal start [session, 9, input, 1] (StopAppFlag true).
        std::vector<lomodelapi::Argument> args={{0,std::to_string(timestamp)},{1,"9"},{2,target_},{3,"1"}};
        Submission candidate;candidate.generation=generation;candidate.timestamp=timestamp;candidate.source=target_;
        try {
            submit_result_=io_.submit(generation,now,args,[&](const Snapshot& s){
                return valid_snapshot(generation,now,s)&&target_allowed(s)&&unchanged(baseline_,s);
            },admit);
        }catch(...){
            // A broken IO contract cannot prove that no reservation/invoke happened.
            submit_result_.status=SubmitResult::Uncertain;submit_result_.attempted=true;
        }
        if(submit_result_.status==SubmitResult::Rejected)return submit_result_;
        // Once admission may have reserved ownership, consume the attempt even
        // when send/correlation failed. No retry, cancellation, or fabricated return.
        submitted_=true;last_timestamp_=timestamp;
        candidate.request=submit_result_.request;submission_=std::move(candidate);
        try {
            if(submit_result_.status!=SubmitResult::Submitted||!submit_result_.attempted||
               !submit_result_.request||!requests_.insert(submit_result_.request).second)
                submit_result_.status=SubmitResult::Uncertain;
        }catch(...){submit_result_.status=SubmitResult::Uncertain;}
        return submit_result_;
    }
    // A fresh read after a correlated send. active=true only when the model's
    // current source equals the requested input; anything else is still pending.
    bool activation(unsigned generation,uint64_t now,Snapshot& s,bool& active) {
        active=false;
        if(recovery_required()||!submitted_||activated_||finished_||generation!=generation_||
           submit_result_.status!=SubmitResult::Submitted||!read(generation,now,s)||!target_allowed(s))return false;
        if(s.input==target_){active_=s;activated_=true;active=true;}
        return true;
    }
private:
    template<class Session> friend class Supervisor;
    // Owner-thread-only, no reads/callbacks. The supervisor finishes only after
    // the shared session accepted the launcher return at the next generation.
    // Admitted but never released/submitted: nothing was reserved or sent.
    void abandon(unsigned generation) {
        if(!submitting_&&!submitted_&&generation==generation_)finished_=true;
    }
    bool finish(unsigned generation) {
        if(recovery_required()||finished_||!activated_||generation!=generation_)return false;
        finished_=true;return true;
    }
};
}
