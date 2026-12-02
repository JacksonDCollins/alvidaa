// SPDX-License-Identifier: MIT
#include "../alvidaa/shell.hpp"
#include "../alvidaa/c_api.h"
#include <cassert>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
using namespace native_settings;
struct Evidence {
 uint64_t now=1000,generation=0,sequence=0;int writes=0,cancels=0,actions=0;bool complete=false,sawSecret=false,allowCancel=true,extended=false;Contract last=Contract::Count;
 std::string announcements;
 Adapter adapter(){Adapter a;a.context=this;
  a.read=[](void* p,Contract id,Snapshot& s){auto& e=*static_cast<Evidence*>(p);s=Snapshot();s.available=s.qualified=true;s.revision=8;s.expires=e.now+10000;s.minimum=0;s.maximum=100;s.value=40;if(id==Contract::PinConfirm){s.challenge=77;s.pinLength=4;}if(e.extended){s.inputSources={{"HDMI1","HDMI 1"}};BluetoothDevice device;device.address="00:11:22:33:44:55";device.label="Headphones";device.profile=4;s.bluetoothDevices.push_back(device);BroadcastChannel channel;channel.uid="channel1";channel.label="Channel One";channel.standard=BroadcastStandard::DVB;s.channels.push_back(channel);s.tunerProfile=TunerProfile::AustralianDvbt;s.tunerSource=11;s.country="AUS";s.tuningChannels={{"28","Channel 28"}};if(id==Contract::ChangePin){s.authorization=987;s.authorizedGeneration=e.generation;s.authorizedSequence=e.sequence;s.pinLength=4;}if(id==Contract::BluetoothSelect){s.challenge=789;s.challengeGeneration=e.generation;s.challengeSequence=e.sequence;s.pairingCode="112233";}}return true;};
  a.submit=[](void* p,const Request& r){auto& e=*static_cast<Evidence*>(p);++e.writes;e.last=r.id;e.generation=r.generation;e.sequence=r.sequence;e.sawSecret=r.secretSize>0;return true;};
  a.poll=[](void* p,uint64_t,uint64_t,Completion& result){auto& e=*static_cast<Evidence*>(p);if(!e.complete)return false;e.complete=false;result=Completion();result.generation=e.generation;result.sequence=e.sequence;result.result=Result::Succeeded;result.settled=true;return true;};
  a.cancel=[](void* p,uint64_t,uint64_t){auto& e=*static_cast<Evidence*>(p);++e.cancels;return e.allowCancel;};a.revoke=[](void*,uint64_t){};a.pairChoice=[](void*,uint64_t,uint64_t,uint64_t,bool){return true;};return a;
 }
};
static std::string readFile(const std::string& path){std::ifstream f(path);std::ostringstream s;s<<f.rdbuf();return s.str();}
int main(int argc,char** argv){
 if(argc!=3)return 2;
 int assets=open(argv[1],O_RDONLY|O_DIRECTORY|O_NOFOLLOW);int state=open(argv[2],O_RDONLY|O_DIRECTORY|O_NOFOLLOW);assert(assets>=0&&state>=0);
 Evidence e;alvidaa::Hooks hooks;hooks.context=&e;hooks.action=[](void* p,alvidaa::Action,const std::string&,bool){++static_cast<Evidence*>(p)->actions;return true;};hooks.announce=[](void* p,const std::string& text){static_cast<Evidence*>(p)->announcements+=text+"\n";};
 alvidaa::Shell shell(assets,state,hooks);assert(shell.settingsAdapter(e.adapter()));shell.resume(e.now,1800000000000);assert(shell.catalog("{\"apps\":[],\"inputs\":[]}"));
 auto draw=[&](){assert(shell.render());assert(shell.hostPixels());};
 auto key=[&](alvidaa::Key key){e.now+=10;shell.key(key,true,e.now);/* Held D-pad keys repeat; only the single-shot keys must drop a second key-down. */if(key==alvidaa::Select||key==alvidaa::Back||key==alvidaa::Home)assert(!shell.key(key,true,e.now+1));shell.key(key,false,e.now+2);shell.tick(e.now,1800000000000+e.now);};
 auto category=[&](unsigned c){key(alvidaa::Home);key(alvidaa::Down);for(int i=0;i<8;++i)key(alvidaa::Left);key(alvidaa::Right);key(alvidaa::Select);for(unsigned i=0;i<c;++i)key(alvidaa::Down);key(alvidaa::Select);};
 draw();for(unsigned c=0;c<9;++c){category(c);draw();}
 // Scalar editor, physical confirmation, pending and correlated completion.
 category(1);key(alvidaa::Select);draw();key(alvidaa::Right);key(alvidaa::Select);draw();assert(e.writes==0);key(alvidaa::Select);assert(e.writes==1);draw();assert(!shell.settingsAdapter(e.adapter()));e.complete=true;e.now+=100;shell.tick(e.now,1800000000000+e.now);draw();
 // Network setup with a masked native keyboard (SSID and MAC remain non-secret).
 category(2);for(int i=0;i<5;++i)key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();assert(shell.saveView(state));std::string view=readFile(std::string(argv[2])+"/view.json");assert(view.find("password")==std::string::npos);key(alvidaa::Back);key(alvidaa::Back);
 // The tuning prerequisite dialog is concrete and cannot start an unqualified scan.
 category(3);key(alvidaa::Select);draw();key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Select);draw();assert(e.writes==1);
 // Physical PIN digits, masked rendering, secret-free snapshots and announcements.
 category(4);for(int i=0;i<3;++i)key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();
 key(alvidaa::Digit8);key(alvidaa::Digit7);key(alvidaa::Digit6);key(alvidaa::Digit5);draw();assert(shell.saveView(state));view=readFile(std::string(argv[2])+"/view.json");assert(view.find("8765")==std::string::npos);assert(shell.status().find("8765")==std::string::npos);assert(e.announcements.find("8765")==std::string::npos);
 // PIN keypad: ten digits then delete, clear, done, in a ten-column native grid.
 key(alvidaa::Down);key(alvidaa::Right);key(alvidaa::Right);key(alvidaa::Select);draw();key(alvidaa::Select);assert(e.writes==2&&e.sawSecret);draw();assert(shell.suspend());assert(e.cancels==1);assert(!shell.render());shell.resume(e.now,1800000000000);assert(shell.restoreView(state));draw();
 // A stale raster revision cannot activate a restored checkpoint.
 assert(!shell.pointer(350,270,true,shell.revision()-1,e.now));assert(e.writes==2);
 // Reviewer regression: Home/Back and external suspend cannot release ownership.
 category(1);key(alvidaa::Select);key(alvidaa::Select);key(alvidaa::Select);assert(e.writes==3);e.allowCancel=false;draw();const auto* retained=shell.hostPixels();key(alvidaa::Home);key(alvidaa::Back);assert(e.actions==0);assert(shell.status().find("\"page\":7")!=std::string::npos);assert(!shell.suspend());assert(shell.hostPixels()==retained);draw();assert(!shell.restoreView(state));e.allowCancel=true;assert(shell.suspend());assert(!shell.render());shell.resume(e.now,1800000000000);key(alvidaa::Home);key(alvidaa::Back);assert(e.actions==1);assert(shell.suspend());
 // Newly implemented screens also render through the existing native raster.
 e.extended=true;shell.resume(e.now,1800000000000);
 category(5);for(int i=0;i<4;++i)key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();key(alvidaa::Back);
 category(3);key(alvidaa::Select);draw();key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Back);
 category(3);key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();key(alvidaa::Select);draw();
 category(1);for(int i=0;i<20;++i)key(alvidaa::Down);key(alvidaa::Select);draw();for(int i=0;i<3;++i)key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();key(alvidaa::Select);draw();assert(e.last==Contract::BluetoothSelect);assert(e.announcements.find("112233")==std::string::npos);key(alvidaa::Down);key(alvidaa::Select);e.complete=true;e.now+=10;shell.tick(e.now,1800000000000+e.now);draw();
 category(4);for(int i=0;i<4;++i)key(alvidaa::Down);key(alvidaa::Select);key(alvidaa::Select);draw();for(int i=0;i<4;++i)key(alvidaa::Digit1);key(alvidaa::Down);key(alvidaa::Right);key(alvidaa::Right);key(alvidaa::Select);key(alvidaa::Select);e.complete=true;e.now+=10;shell.tick(e.now,1800000000000+e.now);draw();
 for(int repeat=0;repeat<2;++repeat){for(int i=0;i<4;++i)key(alvidaa::Digit2);key(alvidaa::Down);key(alvidaa::Right);key(alvidaa::Right);key(alvidaa::Select);draw();}assert(shell.saveView(state));assert(readFile(std::string(argv[2])+"/view.json").find("2222")==std::string::npos);assert(e.announcements.find("2222")==std::string::npos);assert(shell.suspend());
 assert(!mkdirat(state,"adapter-api",0700));int apiState=openat(state,"adapter-api",O_RDONLY|O_DIRECTORY|O_NOFOLLOW);assert(apiState>=0);
 Evidence apiEvidence;timespec time;clock_gettime(CLOCK_MONOTONIC,&time);apiEvidence.now=uint64_t(time.tv_sec)*1000+uint64_t(time.tv_nsec)/1000000;
 auto* api=alvidaa_ui_open(assets,apiState,nullptr,nullptr);assert(api);assert(alvidaa_ui_set_native_settings_adapter(api,apiEvidence.adapter()));
 auto apiKey=[&](alvidaa::Key k){alvidaa_ui_key(api,int(k),1);alvidaa_ui_key(api,int(k),0);const auto* p=alvidaa_ui_presentation(api);p->poll(p->context);};
 apiKey(alvidaa::Down);apiKey(alvidaa::Right);apiKey(alvidaa::Select);apiKey(alvidaa::Down);apiKey(alvidaa::Select);apiKey(alvidaa::Select);apiKey(alvidaa::Select);apiKey(alvidaa::Select);assert(apiEvidence.writes==1);
 apiEvidence.allowCancel=false;assert(!alvidaa_ui_suspend(api));assert(!alvidaa_ui_close(api));assert(!alvidaa_ui_set_native_settings_adapter(api,apiEvidence.adapter()));const auto* presentation=alvidaa_ui_presentation(api);presentation->poll(presentation->context);assert(alvidaa_ui_status(api));
 apiEvidence.allowCancel=true;const int cancellations=apiEvidence.cancels;assert(alvidaa_ui_close(api));assert(apiEvidence.cancels==cancellations+1);api=nullptr;close(apiState);
 close(state);close(assets);std::cout<<"native raster: nine settings categories, scalar confirmation, network/password, tuning prerequisites, PIN digits, secret-free view/status/announcements, suspend cancellation and stale-pointer rejection passed\n";
}
