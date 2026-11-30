// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native_source_model.hpp"
#include <limits>
#include <utility>

namespace native_source {
// No window, key injection or alternate lifecycle lives here. Session is the
// shared NativeSession; its Emit callback routes source events to event(), and
// close-display/display stay on the renderer path. Stock VIDAA bar:
//   select (fresh admission, refusal is only a UI notice) -> display handoff
//   (graphics kept; the renderer hides its window at opacity 0 over the video
//   plane, native_replacement.cpp source_osd_*) ->
//   baseline re-admission -> final-admission submit -> poll current source until
//   it equals the target (bounded) -> Native -> Home -> launcher at generation+1.
template<class Session> class Supervisor {
    Session& session_;
    Model& model_;
    std::function<uint64_t()> clock_,timestamp_;
    std::function<bool(unsigned,const std::string&,const Snapshot&)> admit_;
    uint64_t activation_timeout_,poll_interval_,activation_deadline_=0,next_poll_=0,read_sequence_=0;
    unsigned generation_=0;
    std::string selection_;
    bool polling_=false;
    bool owns_lifecycle() const {
        return generation_&&generation_==session_.generation()&&selection_==session_.selection()&&
            session_.state()!=Session::Drawing&&!session_.terminal();
    }
    void retire(){
        if(session_.terminal())model_.require_recovery();
        generation_=0;selection_.clear();polling_=false;activation_deadline_=next_poll_=0;
    }
    void fail(const char* reason){model_.require_recovery();session_.fail(reason);retire();}
    // Local read sequence handed to the shared session: each fresh read after
    // the baseline is later than it. Not a vendor revision or receipt.
    // A read can lose a race with the source's own state callbacks while it
    // starts; that is retried within the bounded activation window.
    void poll(unsigned generation) {
        Snapshot snapshot;bool active=false;
        const bool read=model_.activation(generation,clock_(),snapshot,active);
        if(model_.recovery_required()){fail("source-activation-read");return;}
        session_.tick(clock_());
        if(session_.terminal()){retire();return;}
        if(clock_()>=activation_deadline_){fail("source-activation-timeout");return;}
        if(read&&active){session_.observation(generation,selection_,++read_sequence_,true,clock_());return;}
        polling_=true;next_poll_=clock_()+poll_interval_;
    }
public:
    Supervisor(Session& session,Model& model,std::function<uint64_t()> clock,
               std::function<uint64_t()> timestamp,
               std::function<bool(unsigned,const std::string&,const Snapshot&)> admit,
               uint64_t activation_timeout=10000,uint64_t poll_interval=200)
        :session_(session),model_(model),clock_(std::move(clock)),timestamp_(std::move(timestamp)),
         admit_(std::move(admit)),activation_timeout_(activation_timeout),poll_interval_(poll_interval){}
    const Model& model() const {return model_;}
    bool active() const {return generation_!=0;}
    // UI entry after the caller's physical-gesture/ownership checks. Fresh
    // admission happens BEFORE the shared session releases graphics, so a locked
    // or unavailable input is refused without leaving Drawing.
    bool select(const std::string& selection) {
        if(generation_||source_id(selection).empty()||session_.state()!=Session::Drawing||session_.terminal()||
           !admit_||!activation_timeout_)return false;
        const unsigned generation=session_.generation();
        if(!model_.prepare(generation,selection,clock_()))return false;
        generation_=generation;selection_=selection;
        session_.select(selection,clock_()); // Synchronously emits prepare -> admission.
        if(session_.state()==Session::Releasing&&session_.generation()==generation&&session_.selection()==selection)return true;
        if(session_.state()==Session::Drawing)model_.abandon(generation);
        else fail("source-select-rejected");
        retire();return false;
    }
    // true = consumed (including a rejected source event). phase/display/failure/
    // close-display/stop remain on the shared entry-point path, never swallowed.
    bool event(const char* action,unsigned generation,const char* detail) {
        const std::string op=action,selection=detail;
        if(op=="prepare"){
            if(source_id(selection).empty())return false;
            if(!generation_||generation!=generation_||selection!=selection_||generation!=session_.generation()){
                fail("source-unadmitted-prepare");return true;
            }
            if(session_.state()!=Session::Preparing){fail("source-prepare-phase");return true;}
            session_.admission(generation,true,clock_());
            return true;
        }
        if(!owns_lifecycle()){retire();return false;}
        if(generation!=generation_)return false;
        if(op=="state"){
            if(session_.state()==Session::Baseline){
                Snapshot snapshot;
                if(!model_.baseline(generation,clock_(),snapshot)){fail("source-baseline");return true;}
                session_.tick(clock_());
                if(!session_.terminal())session_.observation(generation,selection_,++read_sequence_,true,clock_());
            }else if(session_.state()==Session::Activating&&!polling_)poll(generation);
            else fail("source-state-phase");
            return true;
        }
        if(op=="launch"){
            if(session_.state()!=Session::Launching||selection!=selection_||selection!=route(model_.target())){
                fail("source-submit-rejected");return true;
            }
            const uint64_t now=clock_();
            if(now>std::numeric_limits<uint64_t>::max()-activation_timeout_){fail("source-submit-rejected");return true;}
            const auto result=model_.submit(generation,timestamp_(),now,[&](const Snapshot& snapshot){
                session_.tick(clock_()); // All blocking reads have already completed.
                return session_.state()==Session::Launching&&session_.generation()==generation&&
                    session_.selection()==selection&&admit_(generation,selection,snapshot);
            });
            if(result.status!=SubmitResult::Submitted){
                // Neither failure path resumes Drawing. Uncertain retains the
                // model/reservation barrier; the process exits for stock recovery.
                fail(result.status==SubmitResult::Uncertain?"source-submit-uncertain":"source-submit-rejected");return true;
            }
            activation_deadline_=now+activation_timeout_;
            session_.tick(clock_());
            if(session_.terminal()){retire();return true;}
            // The send is not activation; Activating polls the current source.
            session_.launched(generation,true,clock_());
            return true;
        }
        if(op=="wait-return"){
            if(session_.state()!=Session::Native||selection!=selection_||!model_.activated())fail("source-native-phase");
            return true;
        }
        return false;
    }
    // Private transport queue only, never the Plex observer queue or stdout.
    void action_error(unsigned request){
        if(owns_lifecycle()&&request&&request==model_.submission().request)fail("source-action-error");
    }
    void invalidated(){if(owns_lifecycle())fail("source-observer-invalidated");else retire();}
    void tick() {
        if(!owns_lifecycle()){retire();return;}
        const auto now=clock_();session_.tick(now);
        if(session_.terminal()){retire();return;}
        if(activation_deadline_&&(session_.state()==Session::Launching||session_.state()==Session::Activating)&&
           now>=activation_deadline_){fail("source-activation-timeout");return;}
        if(polling_&&now>=next_poll_&&session_.state()==Session::Activating){polling_=false;poll(generation_);}
    }
    // The production Home route (and the trial's injected equivalent). There is
    // no source release call to make; the launcher regains focus via the shared
    // session's ordinary return to Drawing at the next generation.
    bool home() {
        if(!owns_lifecycle()||session_.state()!=Session::Native||!model_.activated())return false;
        const unsigned generation=generation_;
        const std::string selection=selection_;
        session_.returned(generation,selection,session_.return_sequence()+1,true);
        if(session_.state()!=Session::Drawing||session_.generation()!=generation+1){fail("source-return-session-rejected");return false;}
        if(!model_.finish(generation)){fail("source-return-finish");return false;}
        retire();return true;
    }
};
}
