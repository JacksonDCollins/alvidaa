/* Host-only finite navigation contract; no device or vendor calls. */
#include "shell.hpp"
#include "c_api.h"
#include <cassert>
#include <fcntl.h>
#include <iostream>
#include <fstream>
#include "vendor/picojson.h"
#include <unistd.h>
using namespace alvidaa;
int main(int argc,char** argv){
 assert(argc==4);const std::string test=argv[1];
 int assets=open(argv[2],O_RDONLY|O_DIRECTORY),state=open(argv[3],O_RDONLY|O_DIRECTORY);
 assert(assets>=0&&state>=0);
 int actions=0,announcements=0;
 const bool ordinaryReturn=test=="normal-return"||test=="normal-return-recent";
 struct Counters {int* actions;int* announcements;Shell* shell;bool accept;std::string last;} counters{&actions,&announcements,nullptr,true,""};
 Hooks hooks;hooks.navigationOnly=test!="normal"&&!ordinaryReturn;hooks.context=&counters;
 hooks.action=[](void* c,Action,const std::string& id,bool){auto& count=*static_cast<Counters*>(c);++*count.actions;count.last=id;return count.accept&&(!count.shell||count.shell->suspend());};
 hooks.announce=[](void* c,const std::string&){++*static_cast<Counters*>(c)->announcements;};
 if(test=="c-api"){
  auto* ui=alvidaa_ui_open_navigation(assets,state);assert(ui);
  assert(!alvidaa_ui_key(ui,LAUNCH_SELECT,1));
  assert(!alvidaa_ui_set_native_settings_adapter(ui,native_settings::Adapter{}));
  assert(!alvidaa_ui_restore_view(ui,state));
  assert(alvidaa_ui_navigation(ui,1,LAUNCH_DOWN,1));
  assert(alvidaa_ui_navigation(ui,2,LAUNCH_DOWN,0));
  assert(alvidaa_ui_navigation(ui,3,LAUNCH_SELECT,1));
  assert(alvidaa_ui_navigation(ui,4,LAUNCH_SELECT,0));
  assert(!alvidaa_ui_navigation(ui,5,LAUNCH_SELECT,1));
  alvidaa_ui_str_resume(ui);
  assert(alvidaa_ui_close(ui));
 }else{
  Shell ui(assets,state,hooks);ui.resume(1000,1800000000000);
  assert(ui.catalog(R"({"apps":[{"id":"42","name":"Plex"}],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));
  auto nav=[&](unsigned step,Key key,bool down){return ui.navigation(step,key,down,1000+step);};
  if(test=="sequence"){
   assert(nav(1,Down,true));assert(nav(2,Down,false));
   assert(ui.status().find("\"page\":1")!=std::string::npos);
   assert(ui.status().find("\"shortcut\":0")!=std::string::npos);
   assert(nav(3,Select,true));assert(nav(4,Select,false));
   assert(ui.status().find("\"page\":2")!=std::string::npos);
   assert(!nav(5,Select,true));assert(!nav(1,Down,true));
  }else if(test=="normal"){
   assert(!nav(1,Down,true));assert(ui.key(Down,true,1001));ui.key(Down,false,1002);
   assert(ui.key(Select,true,1003));ui.key(Select,false,1004);
   assert(ui.key(Select,true,1005));assert(actions==1);assert(announcements>0);
  }else if(ordinaryReturn){
   counters.shell=&ui;
   uint64_t time=1100;
   auto tap=[&](Key key){ui.key(key,true,++time);ui.key(key,false,++time);};
   auto selected=[&](){
    assert(ui.saveView(state));
    std::ifstream file(std::string(argv[3])+"/view.json");picojson::value value;
    assert(picojson::parse(value,file).empty());return value.get("app").get<std::string>();
   };
   assert(ui.catalog(R"({"apps":[{"id":"a"},{"id":"b"},{"id":"42"},{"id":"c"}],"inputs":[]})"));
   tap(Down);tap(Select);tap(Right);tap(Right);assert(selected()=="42");
   // Denied launch must keep focus and must not suspend the shell.
   counters.accept=false;tap(Select);assert(selected()=="42"&&actions==1);
   counters.accept=true;tap(Select);assert(counters.last=="42"&&actions==2);
   assert(!ui.key(Right,true,++time));assert(selected()=="42");
   // Catalog changes during handoff reconcile stable identity, not old index.
   assert(ui.catalog(R"({"apps":[{"id":"c"},{"id":"42"},{"id":"b"},{"id":"a"}],"inputs":[]})"));
   ui.resume(++time,1800000001000);assert(selected()=="42");
   tap(Select);assert(counters.last=="42"&&actions==3);assert(selected()=="42");
   // Non-Plex tiles launch only with the publisher's complete-launch-fields marker.
   assert(ui.catalog(R"({"apps":[{"id":"b","launchable":true},{"id":"c","launchable":true}],"inputs":[]})"));
   const std::string fallback=selected();assert(fallback=="b"||fallback=="c");
   ui.resume(++time,1800000002000);tap(Select);
   assert(counters.last==fallback&&actions==4);
   ui.resume(++time,1800000003000);
   assert(ui.catalog(R"({"apps":[],"inputs":[]})"));assert(selected().empty());
   tap(Select);assert(actions==4);
   tap(Back);assert(ui.status().find("\"page\":1")!=std::string::npos);
   tap(Home);assert(ui.status().find("\"page\":0")!=std::string::npos);
  }else if(test=="order"){
   assert(!nav(2,Down,false));assert(!nav(1,Down,true));
  }else if(test=="wrong-key"){
   assert(!nav(1,Select,true));assert(!nav(1,Down,true));
  }else if(test=="replay"){
   assert(nav(1,Down,true));assert(!nav(1,Down,true));assert(!nav(2,Down,false));
  }else if(test=="release"){
   assert(nav(1,Down,true));assert(!nav(2,Down,true));
  }else if(test=="suspended"){
   assert(ui.suspend());assert(!nav(1,Down,true));
  }else if(test=="mutation"){
   for(int k=Up;k<KeyCount;++k){assert(!ui.key(Key(k),true,1001));assert(!ui.key(Key(k),false,1002));}
   assert(!ui.pointer(100,100,true,0,1003));assert(!ui.restoreView(state));
   assert(!ui.settingsAdapter(native_settings::Adapter{}));
   // Auto-switch preference (written by the host fixture) must not call action.
   ui.tick(10000,1800000010000);assert(actions==0&&announcements==0);
  }else if(test=="unexpected"){
   // A pending auto-switch is not the fresh Dock expected by this trial.
   assert(!nav(1,Down,true));
  }else assert(false);
  if(test!="normal"&&!ordinaryReturn)assert(actions==0&&announcements==0);
 }
 close(assets);close(state);std::cout<<test<<" passed\n";
}
