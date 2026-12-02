/* Host-only bounded Plex trial; fake action acceptance is explicitly test input. */
#include "shell.hpp"
#include "c_api.h"
#include <cassert>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace alvidaa;
int main(int argc,char** argv){
 assert(argc==4);std::string test=argv[1],statePath=argv[3];
 int a=open(argv[2],O_RDONLY|O_DIRECTORY),s=open(argv[3],O_RDONLY|O_DIRECTORY);assert(a>=0&&s>=0);
 int calls=0,announcements=0;
 struct State {int& calls;int& announcements;bool accept;} state{calls,announcements,test!="denied"};
 Hooks hooks;hooks.plexTrial=true;hooks.context=&state;
 hooks.action=[](void* p,Action action,const std::string& id,bool selection){auto& c=*static_cast<State*>(p);assert(action==Launch&&id=="42"&&selection);++c.calls;return c.accept;};
 hooks.announce=[](void* p,const std::string&){++static_cast<State*>(p)->announcements;};
 const std::string prefs=R"({"alvidaa_groups":[{"name":"First","apps":["other0"]},{"name":"Rest","apps":["other1","42"]}]})";
 if(test=="wrap"){int fd=openat(s,"alvidaa-prefs.json",O_WRONLY|O_CREAT|O_EXCL,0600);assert(fd>=0);assert(write(fd,prefs.data(),prefs.size())==ssize_t(prefs.size()));close(fd);}
 Shell ui(a,s,hooks);ui.resume(1000,1800000000000);
 const bool traverse=test=="not-first"||test=="artwork"||test=="reordered"||test=="navigation-replay"||test=="maximum"||test=="wrap";
 const unsigned target=test=="maximum"?127:traverse?2:0;
 std::string catalog="{\"apps\":[";
 for(unsigned i=0;i<target;++i)catalog+="{\"id\":\"other"+std::to_string(i)+"\"},";
 catalog+=(test=="wrong-app"||test=="absent")?"{\"id\":\"43\",\"name\":\"Plex\"}":test=="locked"?"{\"id\":\"42\",\"locked\":true}":"{\"id\":\"42\",\"name\":\"Plex\"}";
 catalog+="],\"inputs\":[]";if(test=="snapshot"||test=="stale")catalog+=",\"snapshot\":true";catalog+="}";
 auto publish=[&](const std::string& data){std::ofstream(statePath+"/catalog.json")<<data;};
 publish(catalog);assert(ui.catalog(catalog));
 auto step=[&](unsigned n){return ui.plexTrial(n,1000+n);};
 const bool success=test=="success"||test=="not-first"||test=="artwork"||test=="maximum";
 if(test=="wrong-state"){assert(ui.suspend());assert(!step(1));}
 else if(test=="order"){assert(!step(2));assert(!step(1));}
 else if(test=="replay"){assert(step(1));assert(!step(1));assert(!step(2));}
 else {
  for(int k=Up;k<KeyCount;++k){assert(!ui.key(Key(k),true,1001));assert(!ui.key(Key(k),false,1002));}
  assert(!ui.pointer(100,100,true,0,1003));assert(!ui.settingsAdapter(native_settings::Adapter{}));
  assert(!ui.restoreView(s));assert(!ui.saveView(s));assert(!ui.navigation(1,Down,true,1001));
  assert(step(1));assert(step(2));
  if(test=="duplicate")publish(R"({"apps":[{"id":"42"},{"id":"42"}],"inputs":[]})");
  if(test=="wrong-app"||test=="absent"||test=="locked"||test=="snapshot"||test=="stale"||test=="duplicate"){
   assert(!step(3));assert(!step(3));
  }else{
   assert(step(3));assert(step(4));
   if(test=="changed")publish("{}");
   if(test=="disappeared")publish(R"({"apps":[{"id":"43"}],"inputs":[]})");
   if(test=="changed"||test=="disappeared"||test=="wrap")assert(!step(5));
   else {
    for(unsigned n=5;n<5+target*2;++n){
     assert(ui.plexTrialKey(n)==Right);assert(step(n));
     if(test=="reordered"){
      publish(R"({"apps":[{"id":"other1"},{"id":"other0"},{"id":"42"}],"inputs":[]})");assert(!step(n+1));break;
     }
     if(test=="navigation-replay"){assert(!step(n));assert(!step(n+1));break;}
     if(test=="artwork"){auto changed=catalog;auto at=changed.find("Plex");changed.replace(at,4,"Plex\",\"iconKey\":\"plex_artwork");publish(changed);}
    }
    if(test!="reordered"&&test!="navigation-replay"){
     const unsigned select=5+target*2;assert(ui.plexTrialKey(select)==Select);
     assert(step(select)==success);
     if(success){assert(calls==1);assert(ui.suspend());ui.resume(2000,1800000001000);assert(ui.status().find("\"selectedApp\":\"42\"")!=std::string::npos);assert(ui.status().find("\"index\":"+std::to_string(target))!=std::string::npos);assert(ui.status().find("\"page\":2")!=std::string::npos);}
     assert(!step(select));assert(!step(select+1));
    }
   }
  }
  assert(!step(1));
 }
 assert(calls==((success||test=="denied")?1:0));assert(announcements==0);
 if(test=="wrap"){std::ifstream file(statePath+"/alvidaa-prefs.json");std::string actual;std::getline(file,actual);assert(actual==prefs);}
 else assert(access((statePath+"/alvidaa-prefs.json").c_str(),F_OK)!=0);
 close(a);close(s);std::cout<<test<<" passed\n";
}
