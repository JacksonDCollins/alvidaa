// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native_model_service.hpp"
#include "native_settings_contracts.hpp"
#include <memory>

// Internal transport only: no raw writable key is accepted from UI/catalog data.
// New workflow setters are deliberately not admission: the adapter below has a
// separate, fail-closed qualification boundary.
class NativeSettingsRpc {
public:
    struct Tag {
        uint64_t generation=0,sequence=0;unsigned stage=0;
        bool operator==(const Tag& b)const{return generation==b.generation&&sequence==b.sequence&&stage==b.stage;}
    };
    struct Observation {Tag tag;unsigned request=0;bool error=false;int code=0;};
    // ABI injection is for host tests, never reachable through command metadata.
    struct Abi {
        void* root=nullptr;
        int (*type)(void*,const std::string&)=nullptr;
        int (*connect)(void*,const std::string&,lomodelapi::Observer*,void*&)=nullptr;
        void (*disconnect)(void*,const std::string&,lomodelapi::Observer*,void*)=nullptr;
        int (*integer)(void*)=nullptr;int (*minimum)(void*)=nullptr;int (*maximum)(void*)=nullptr;
        void (*string)(void*,std::string&)=nullptr;
        void (*size)(void*,int&)=nullptr;void (*vector)(void*,std::vector<std::string>&)=nullptr;
        int (*setInteger)(void*,int)=nullptr;void (*setString)(void*,const std::string&)=nullptr;
        void (*invoke)(void*,unsigned&,const std::vector<lomodelapi::Argument>&)=nullptr;
    };
private:
    struct Action final:lomodelapi::ObserverAction {
        std::mutex mutex;std::deque<Observation> events;Tag tag;unsigned request=0;bool invalid=false;
        void invalidated()override{std::lock_guard<std::mutex> l(mutex);invalid=true;}
        void result(unsigned id,const std::vector<lomodelapi::Argument>& values)override{
            // Never copy result strings: a verdict schema is not yet qualified.
            if(values.size()>32){invalidated();return;}
            push(id,false,int(values.size()));
        }
        void error(unsigned id,int code)override{push(id,true,code);}
        void push(unsigned id,bool error,int code){std::lock_guard<std::mutex> l(mutex);if(events.size()>=32){invalid=true;return;}Observation e;e.tag=tag;e.request=id;e.error=error;e.code=code;events.push_back(e);}
    };
    Abi abi_;std::recursive_mutex& gate_;NativeModelService* model_=nullptr;
    std::unique_ptr<Action> action_;void* actionAccess_=nullptr;std::string actionKey_;
    bool attach(const char* key,int type,lomodelapi::Observer* observer,void*& access){
        if(!abi_.root||!abi_.type||!abi_.connect||!abi_.disconnect||abi_.type(abi_.root,key)!=type)return false;
        if(abi_.connect(abi_.root,key,observer,access)<0||!access)return false;
        return (*reinterpret_cast<const std::ptrdiff_t* const*>(access))[-2]==0;
    }
    struct Connection {
        NativeSettingsRpc& owner;const char* key;void* access=nullptr;
        Connection(NativeSettingsRpc& o,const char* k):owner(o),key(k){}
        ~Connection(){if(access)owner.abi_.disconnect(owner.abi_.root,key,nullptr,access);}
    };
    bool number(const char* key,int& value){Connection c(*this,key);if(!abi_.integer||!attach(key,1,nullptr,c.access))return false;value=abi_.integer(c.access);return true;}
    bool text(const char* key,std::string& value,size_t bound){Connection c(*this,key);if(!abi_.string||!attach(key,2,nullptr,c.access))return false;abi_.string(c.access,value);if(value.size()>bound){value.clear();return false;}return true;}
    bool strings(const char* key,std::vector<std::string>& values,size_t count,size_t length){
        Connection c(*this,key);int size=-1;
        if(!abi_.size||!abi_.vector||!attach(key,4,nullptr,c.access))return false;
        abi_.size(c.access,size);if(size<0||size_t(size)>count)return false;
        abi_.vector(c.access,values);if(values.size()!=size_t(size)||values.size()>count){values.clear();return false;}
        for(const auto& v:values)if(v.size()>length){values.clear();return false;}
        return true;
    }
    void disconnectAction(){if(actionAccess_)abi_.disconnect(abi_.root,actionKey_,action_.get(),actionAccess_);actionAccess_=nullptr;action_.reset();actionKey_.clear();}
public:
    NativeSettingsRpc(Abi abi,std::recursive_mutex& gate):abi_(abi),gate_(gate){}
    explicit NativeSettingsRpc(NativeModelService& model):gate_(model.rpc_mutex_),model_(&model){
        std::lock_guard<std::recursive_mutex> l(gate_);
        abi_.root=model.root_;abi_.type=model.type_;abi_.connect=model.connect_;abi_.disconnect=model.disconnect_;
        abi_.integer=model.integer_;abi_.string=model.get_;abi_.invoke=model.invoke_;
#define RPC(field,type,name) abi_.field=reinterpret_cast<type>(dlsym(RTLD_DEFAULT,name))
        RPC(minimum,int(*)(void*),"_ZN10lomodelrpc24AccessNumericIntegerImpl6getMinEv");
        RPC(maximum,int(*)(void*),"_ZN10lomodelrpc24AccessNumericIntegerImpl6getMaxEv");
        RPC(setInteger,int(*)(void*,int),"_ZN10lomodelrpc24AccessNumericIntegerImpl8setValueEi");
        RPC(setString,void(*)(void*,const std::string&),"_ZN10lomodelrpc16AccessStringImpl8setValueERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
        RPC(size,void(*)(void*,int&),"_ZN10lomodelrpc22AccessVectorStringImpl7getSizeERi");
        RPC(vector,void(*)(void*,std::vector<std::string>&),"_ZN10lomodelrpc22AccessVectorStringImpl9getVectorERSt6vectorINSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEESaIS7_EE");
#undef RPC
    }
    ~NativeSettingsRpc(){std::lock_guard<std::recursive_mutex> l(gate_);disconnectAction();}
    NativeSettingsRpc(const NativeSettingsRpc&)=delete;NativeSettingsRpc& operator=(const NativeSettingsRpc&)=delete;
    bool initializeWorker(){auto init=reinterpret_cast<void(*)()>(dlsym(RTLD_DEFAULT,"cspOsalInitThread"));if(!init)return false;init();return true;}
    bool policy(){std::lock_guard<std::recursive_mutex> l(gate_);return model_&&model_->policy();}
    bool ownership(unsigned& revision){
        std::lock_guard<std::recursive_mutex> l(gate_);if(!model_||!model_->healthy())return false;
        std::lock_guard<std::mutex> events(model_->mutex_);revision=model_->revision_;return !model_->invalid_;
    }
    bool read(native_settings::Contract id,native_settings::Snapshot& out){
        using namespace native_settings;out=Snapshot();const auto* d=descriptor(id);if(!d)return false;
        std::lock_guard<std::recursive_mutex> l(gate_);
        if(d->kind==Kind::Scalar){
            Connection c(*this,d->key);
            if(!abi_.integer||!abi_.minimum||!abi_.maximum||!attach(d->key,1,nullptr,c.access))return false;
            out.value=abi_.integer(c.access);out.minimum=abi_.minimum(c.access);out.maximum=abi_.maximum(c.access);
            out.available=out.minimum<=out.value&&out.value<=out.maximum;
        }else if(id==Contract::NetworkStatus){out.available=number(d->key,out.value);}
        else if(id==Contract::NetworkAddress){out.available=text(d->key,out.display,64);}
        else if(id==Contract::InputLocks){
            std::string locked;std::vector<std::string> sources;
            if(!text(d->key,locked,10368)||!strings("kilby.sl2.vstr.source.input.name",sources,128,240)||sources.size()%4)return false;
            for(size_t i=0;i<sources.size();i+=4){std::string token=sources[i];for(char& c:token)if(c>='a'&&c<='z')c-=32;
                if(!sourceToken(token))return false;
                out.inputSources.push_back({token,sources[i+2]});}
            size_t at=0;while(at<locked.size()){size_t end=locked.find(',',at);if(end==std::string::npos)end=locked.size();std::string token=locked.substr(at,end-at);if(!sourceToken(token)||out.lockedSources.size()>=128)return false;out.lockedSources.push_back(token);at=end+1;}
            out.available=true;
        }else if(id==Contract::ManualTune){
            std::vector<std::string> channels;if(!strings("kilby.sl2.vstr.get.dvbt.channel.number",channels,256,160))return false;
            for(const auto& c:channels)if(boundedIdentity(c))out.tuningChannels.push_back({c,c});else return false;
            out.available=true; // NOT country/source/profile qualification.
        }else return false; // Includes PIN/password/challenge storage: no read path.
        return out.available;
    }
    // Executes one freshly validated fixed-recipe stage. Admission runs under
    // the shared RPC gate AFTER attachment, immediately before the vendor call.
    // It must atomically reserve in-flight work against ownership revocation,
    // not merely check permission. No arbitrary Step/key overload.
    // setterStatus receives the raw numeric setter send status when one ran.
    template<class Admission>
    bool execute(const native_settings::Request& request,const native_settings::Snapshot& snapshot,
                 uint64_t now,unsigned stage,Tag tag,Admission admit,int* setterStatus=nullptr){
        using namespace native_settings;std::vector<Step> steps;
        if(tag.generation!=request.generation||tag.sequence!=request.sequence||tag.stage!=stage||
           request.secretSize||request.id==Contract::PinConfirm||request.id==Contract::ChangePin||
           !validateRequest(request,snapshot,now)||!recipe(request,steps,&snapshot)||stage>=steps.size())return false;
        const Step& s=steps[stage];if(s.arguments.size()>16)return false;
        for(const auto& a:s.arguments)if(a.size()>10368)return false;
        std::lock_guard<std::recursive_mutex> l(gate_);
        // Zero is a client send result, not backend application/settlement.
        if(s.type==StepType::Integer){Connection c(*this,s.key);if(!abi_.setInteger||!attach(s.key,1,nullptr,c.access)||!admit())return false;const int status=abi_.setInteger(c.access,s.integer);if(setterStatus)*setterStatus=status;return status==0;}
        if(s.type==StepType::String){Connection c(*this,s.key);if(!abi_.setString||s.arguments.size()!=1||!attach(s.key,2,nullptr,c.access)||!admit())return false;abi_.setString(c.access,s.arguments[0]);return true;}
        if(s.type!=StepType::Action||!abi_.invoke||action_)return false;
        // StringThenIntegers remains disabled: textual Argument ABI does not
        // establish the SDK's typed mixed-argument conversion contract.
        action_.reset(new Action);action_->tag=tag;actionKey_=s.key;
        if(!attach(s.key,5,action_.get(),actionAccess_)){disconnectAction();return false;}
        std::vector<lomodelapi::Argument> args;
        for(size_t i=0;i<s.arguments.size();++i)args.emplace_back(int8_t(i),s.arguments[i]);
        unsigned requestId=0;
        if(!admit()){disconnectAction();return false;}
        abi_.invoke(actionAccess_,requestId,args);
        {std::lock_guard<std::mutex> eventLock(action_->mutex);action_->request=requestId;}
        return true; // Submission only. An action result is not settlement.
    }
    bool pollAction(Tag tag,Observation& out){
        std::lock_guard<std::recursive_mutex> l(gate_);if(!action_||!(action_->tag==tag))return false;
        std::lock_guard<std::mutex> e(action_->mutex);if(action_->invalid)return false;
        while(!action_->events.empty()){Observation event=action_->events.front();action_->events.pop_front();if(event.request==action_->request&&event.tag==tag){out=event;return true;}}return false;
    }
    // Only after independently observed action settlement, or transport teardown.
    void releaseAction(){std::lock_guard<std::recursive_mutex> l(gate_);disconnectAction();}
};
