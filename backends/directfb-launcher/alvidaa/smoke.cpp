/* MIT. Offline native UI smoke check, not a firmware test. */
#include "shell.hpp"
#include <cassert>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <unistd.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;
 int assets=open(argv[1],O_RDONLY|O_DIRECTORY|O_NOFOLLOW),state=open(argv[2],O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
 if(assets<0||state<0)return 2;
 int prefs=openat(state,"alvidaa-prefs.json",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
 if(prefs<0)return 2;
 const char initial[]="{\"alvidaa_idle_minutes\":1}";
 assert(write(prefs,initial,sizeof(initial)-1)==ssize_t(sizeof(initial)-1));close(prefs);
 struct Evidence{int launches=0,adjusts=0,volume=13;} evidence;
 int& launches=evidence.launches;alvidaa::Hooks hooks;hooks.context=&evidence;
 hooks.action=[](void *p,alvidaa::Action a,const std::string& id,bool physical){auto& e=*static_cast<Evidence*>(p);if(!physical)return false;if(a==alvidaa::AdjustSetting&&id=="0:1"){++e.adjusts;++e.volume;return true;}if(a!=alvidaa::Launch||id!="42")return false;++e.launches;return true;};
 hooks.setting=[](void *p,unsigned id,int& value,int& minimum,int& maximum){if(id!=0)return false;value=static_cast<Evidence*>(p)->volume;minimum=0;maximum=100;return true;};
 alvidaa::Shell ui(assets,state,hooks);close(assets);close(state);
 uint64_t now=1000;const int64_t wall=1800000000000;
 auto tick=[&](uint64_t ms){now+=ms;ui.tick(now,wall+int64_t(now));};
 auto key=[&](alvidaa::Key k){now+=10;ui.key(k,true,now);ui.key(k,false,now+1);tick(350);};
 auto draw=[&](){assert(ui.render());assert(ui.hostPixels());};
 ui.resume(now,wall);assert(ui.catalog(R"({"apps":[{"id":"42","name":"Plex"}],"inputs":[{"id":"9","name":"HDMI 3","connected":true}]})"));draw();
 key(alvidaa::Down);draw();key(alvidaa::Select);draw();key(alvidaa::Select);assert(launches==1);
 int view=open(argv[2],O_RDONLY|O_DIRECTORY|O_NOFOLLOW);assert(view>=0);
 assert(ui.saveView(view));key(alvidaa::Home);assert(ui.restoreView(view));close(view);
 assert(ui.status().find("\"page\":2")!=std::string::npos);draw();
 key(alvidaa::Back);key(alvidaa::Right);key(alvidaa::Right);key(alvidaa::Select);draw();
 key(alvidaa::Down);key(alvidaa::Down);key(alvidaa::Select);draw();key(alvidaa::Select);draw();
 key(alvidaa::Home);draw();tick(60001);assert(ui.status().find("\"idle\":true")!=std::string::npos);draw();
 key(alvidaa::Down);assert(ui.status().find("\"page\":0")!=std::string::npos);draw();
 assert(!ui.catalog(R"({"apps":[{"id":"42","name":"P\u0000lex"}],"inputs":[]})"));draw();
 assert(ui.catalog(R"({"apps":[{"id":"42","name":"Plex","locked":true}],"inputs":[]})"));
 key(alvidaa::Home);key(alvidaa::Down);key(alvidaa::Select);key(alvidaa::Select);assert(launches==1);draw();
 const char* live=R"([{"id":"HDMI3","name":"HDMI3","deviceName":"PlayStation 5","connected":false,"locked":false}])";
 assert(ui.deviceInputs(live));key(alvidaa::Home);draw();
 tick(60001);assert(ui.status().find("\"idle\":true")!=std::string::npos);
 assert(ui.deviceInputs(live));tick(1);assert(ui.status().find("\"idle\":true")!=std::string::npos);
 assert(!ui.deviceInputs("{}"));assert(ui.deviceInputs(nullptr));draw();
 assert(ui.suspend());assert(!ui.render());ui.resume(now,wall);draw();
 key(alvidaa::Home);key(alvidaa::Down);for(int i=0;i<4;++i)key(alvidaa::Left);key(alvidaa::Right);key(alvidaa::Select);
 assert(ui.status().find("\"page\":7")!=std::string::npos);draw();
 key(alvidaa::Down);key(alvidaa::Select); // Native hierarchy -> Sound -> Volume.
 now+=10;assert(ui.key(alvidaa::Right,true,now));assert(!ui.key(alvidaa::Right,true,now+1));ui.key(alvidaa::Right,false,now+2);
 assert(evidence.adjusts==0&&evidence.volume==13);draw();
 key(alvidaa::Left);key(alvidaa::Select);assert(evidence.adjusts==0&&evidence.volume==13);
 assert(ui.status().find("qualified adapter")!=std::string::npos);
 key(alvidaa::Down);key(alvidaa::Select);assert(evidence.adjusts==0);draw();
 key(alvidaa::Back);key(alvidaa::Back);assert(ui.status().find("\"page\":1")!=std::string::npos);
 // Held-key repeat: navigation repeats; action keys stay single-shot.
 assert(ui.catalog(R"({"apps":[{"id":"42","name":"Plex"},{"id":"3","name":"YouTube"},{"id":"1","name":"Netflix"}],"inputs":[{"id":"7","name":"HDMI 1","connected":true},{"id":"8","name":"HDMI 2","connected":true},{"id":"9","name":"HDMI 3","connected":true}]})"));
 key(alvidaa::Home);assert(ui.status().find("\"page\":0")!=std::string::npos&&ui.status().find("\"dock\":0")!=std::string::npos);
 // The dock here holds the adapter's single input, so repeat is checked on the Apps grid.
 key(alvidaa::Down);for(int i=0;i<8;++i)key(alvidaa::Left);key(alvidaa::Select);assert(ui.status().find("\"page\":2")!=std::string::npos&&ui.status().find("\"index\":0")!=std::string::npos);
 now+=10;assert(ui.key(alvidaa::Right,true,now));assert(ui.status().find("\"index\":1")!=std::string::npos);
 assert(ui.key(alvidaa::Right,true,now+455));assert(ui.status().find("\"index\":2")!=std::string::npos);
 ui.key(alvidaa::Right,false,now+500);
 now+=10;assert(ui.key(alvidaa::Back,true,now));assert(!ui.key(alvidaa::Back,true,now+200));ui.key(alvidaa::Back,false,now+210);
 now+=10;assert(ui.key(alvidaa::Home,true,now));assert(!ui.key(alvidaa::Home,true,now+200));ui.key(alvidaa::Home,false,now+210);
 now+=10;assert(ui.key(alvidaa::Select,true,now));assert(!ui.key(alvidaa::Select,true,now+200));ui.key(alvidaa::Select,false,now+210);
 assert(ui.suspend());
 std::cout<<"Native home, shortcuts, apps, settings, TV settings, keyboard, idle/wake, persistence and suspend/resume rendered; owned intents and unavailable controls checked; malformed UTF8 rejected.\n";
}
