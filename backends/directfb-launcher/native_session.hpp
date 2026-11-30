// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <functional>
#include <string>

// Shared by the firmware entry and host driver. Only the owning thread may call
// this controller. Adapters supply evidence; callbacks/focus alone never resume UI.
class NativeSession {
public:
    enum Phase { Idle, Drawing, Preparing, Releasing, Baseline, Launching, Activating, Native, Blocked, Stopped };
    using Emit = std::function<void(const char*, unsigned, const char*)>;
    // Trusted adapter routing, never a predicate derived from mutable catalogue tiles.
    using Allow = std::function<bool(const std::string&)>;
private:
    Emit emit_;
    Allow allow_;
    std::string selection_;
    Phase phase_=Idle;
    unsigned generation_=0;
    uint64_t deadline_=0, timeout_, baseline_=0, return_sequence_=0;
    bool admitted_=false, observation_pending_=false;
    void request_state() { if(!observation_pending_){observation_pending_=true;event("state");} }
    void event(const char* action,const char* detail="") { emit_(action,generation_,detail); }
    void phase(Phase value,const char* label) { phase_=value;event("phase",label); }
    void timed(Phase value,const char* label,uint64_t now) { phase(value,label);deadline_=now+timeout_; }
    void draw() { ++generation_;admitted_=false;phase(Drawing,"launcher");event("display"); }
public:
    explicit NativeSession(Emit emit,uint64_t timeout=15000,Allow allow=Allow())
        :emit_(emit),allow_(allow),timeout_(timeout) {}
    static bool valid_route(const std::string& route) {
        if(route.empty()||route.size()>80)return false;
        for(char c:route)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
            (c>='0'&&c<='9')||c==':'||c=='_'||c=='-'||c=='.'))return false;
        return true;
    }
    const std::string& selection() const { return selection_; }
    Phase state() const { return phase_; }
    unsigned generation() const { return generation_; }
    // Last accepted return sequence, shared by app and source returns.
    uint64_t return_sequence() const { return return_sequence_; }
    bool terminal() const { return phase_==Blocked||phase_==Stopped; }
    void fail(const char* reason) { if(terminal())return;phase(Blocked,"blocked");event("failure",reason); }
    void start(bool sole_owner) { if(phase_!=Idle)return fail("duplicate-start");if(!sole_owner)return fail("stock-owner");draw(); }
    void select(const std::string& app,uint64_t now) {
        if(phase_!=Drawing)return;
        if(!valid_route(app)||(allow_?!allow_(app):app!="42"))return fail("unsupported-app");
        selection_=app;
        timed(Preparing,"preparing",now);event("prepare",selection_.c_str());
    }
    void admission(unsigned generation,bool ok,uint64_t now) {
        if(phase_!=Preparing||generation!=generation_)return fail("invalid-admission");
        // A refusal precedes any release or request: graphics stay owned and the
        // launcher resumes at the next generation, as a refused input switch does.
        if(!ok){event("refused",selection_.c_str());draw();return;}
        admitted_=true;timed(Releasing,"releasing",now);event("close-display","approved");
    }
    void released(unsigned generation,bool clean,uint64_t now) {
        if(generation!=generation_||(phase_!=Drawing&&phase_!=Releasing))return fail("unexpected-release");
        if(!clean)return fail("display-cleanup-failed");
        if(phase_==Drawing){cancel();return;}
        if(!admitted_)return fail("admission-denied");
        timed(Baseline,"launching",now);request_state();
    }
    void observation(unsigned generation,const std::string& app,uint64_t revision,bool fresh,uint64_t now) {
        if(generation!=generation_||!observation_pending_||(phase_!=Baseline&&phase_!=Activating))return fail("unexpected-state");
        observation_pending_=false;
        if(!fresh)return fail("unconfirmed-state");
        if(phase_==Baseline){baseline_=revision;timed(Launching,"launching",now);event("launch",selection_.c_str());return;}
        if(app==selection_&&revision>baseline_){phase(Native,"native");event("wait-return",selection_.c_str());}
    }
    void launched(unsigned generation,bool accepted,uint64_t now) {
        if(phase_!=Launching||generation!=generation_)return fail("unexpected-launch-result");
        if(!accepted)return fail("launch-rejected");
        timed(Activating,"launching",now);request_state();
    }
    void returned(unsigned generation,const std::string& app,uint64_t sequence,bool owned_fresh) {
        if(phase_!=Native||generation!=generation_||app!=selection_||!owned_fresh||sequence<=return_sequence_)
            return fail("invalid-return");
        return_sequence_=sequence;draw();
    }
    void tick(uint64_t now) {
        if(phase_==Preparing||phase_==Releasing||phase_==Baseline||phase_==Launching||phase_==Activating){
            if(now>=deadline_)return fail("service-timeout");
            if(phase_==Activating)request_state();
        }
    }
    void cancel() { if(phase_!=Stopped){phase(Stopped,"stopped");event("stop");} }
};
