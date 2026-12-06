"""Host tests for the C++ controller used by both native and simulated entries."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
FIXTURE = r'''
#include "native_session_protocol.hpp"
#include <cassert>
#include <vector>
struct Event {std::string action,detail;unsigned generation;};
int main(){
 std::vector<Event> events;
 auto emit=[&](const char* a,unsigned g,const char* d){events.push_back({a,d,g});};
 auto launched=[&](NativeSession& s){
  s.select("42",10);assert(s.state()==NativeSession::Preparing);
  s.admission(s.generation(),true,11);assert(s.state()==NativeSession::Releasing);
  s.released(s.generation(),true,12);assert(s.state()==NativeSession::Baseline);
  s.observation(s.generation(),"none",1,true,13);assert(s.state()==NativeSession::Launching);
  s.launched(s.generation(),true,14);s.observation(s.generation(),"42",2,true,15);
  assert(s.state()==NativeSession::Native);
 };
 {NativeSession s(emit);s.start(true);for(unsigned i=1;i<=50;i++){
  assert(s.generation()==i);launched(s);s.tick(9999999);assert(s.state()==NativeSession::Native);
  s.returned(i,"42",i,true);assert(s.state()==NativeSession::Drawing);
 }s.cancel();assert(s.state()==NativeSession::Stopped);}
 for(unsigned mode=0;mode<5;mode++){
  NativeSession s(emit);s.start(true);launched(s);
  s.returned(mode==0?2:1,mode==1?"foreign":"42",mode==2?0:1,mode!=3);
  if(mode<4)assert(s.state()==NativeSession::Blocked);
  else {launched(s);s.returned(2,"42",1,true);assert(s.state()==NativeSession::Blocked);}
 }
 {NativeSession s(emit);s.start(false);assert(s.state()==NativeSession::Blocked);assert(s.generation()==0);}
 {NativeSession s(emit);s.start(true);s.select("42",0);s.admission(1,true,0);s.released(1,false,0);assert(s.state()==NativeSession::Blocked);}
 // A refused admission never releases graphics: the launcher resumes at the next generation.
 {NativeSession s(emit,100);s.start(true);s.select("42",0);const size_t before=events.size();s.admission(1,false,0);
  assert(s.state()==NativeSession::Drawing&&s.generation()==2);
  assert(events.size()==before+3&&events[before].action=="refused"&&events[before].detail=="42"&&events[before].generation==1&&events[before+1].detail=="launcher");
  s.tick(100);assert(s.state()==NativeSession::Drawing);s.released(2,true,0);assert(s.state()==NativeSession::Stopped);}
 {NativeSession s(emit);s.start(true);s.select("42",0);s.admission(1,false,0);launched(s);assert(s.generation()==2);}
 {NativeSession s(emit,100);s.start(true);s.select("42",0);s.tick(100);assert(s.state()==NativeSession::Blocked);}
 {NativeSession s(emit,100);s.start(true);s.select("42",0);s.admission(1,true,0);s.released(1,true,0);
  s.observation(1,"none",7,true,0);s.launched(1,true,0);s.observation(1,"42",7,true,1);
  assert(s.state()==NativeSession::Activating);s.tick(100);assert(s.state()==NativeSession::Blocked);}
 {NativeSession s(emit);s.start(true);assert(!session_command(s,"admit -1 1",0));
  assert(!session_command(s,"admit 1 2",0));assert(!session_command(s,"admit 1 1 extra",0));
  assert(!session_command(s,"start 1",0));assert(!session_command(s,"select 42",0));
  assert(!session_command(s," release 1 1",0));
  assert(!session_command(s,std::string(161,'x'),0));
  assert(!session_command(s,"return 1 42 18446744073709551616 1",0));}
 {NativeSession s(emit,100);s.start(true);s.select("42",0);
  assert(!session_command(s,"admit 1 1",101));assert(s.state()==NativeSession::Blocked);}
 {NativeSession s(emit);s.start(true);s.select("42",0);s.admission(1,true,1);
  s.admission(1,true,2);assert(s.state()==NativeSession::Blocked);}
 // Default authority remains exactly Plex42, including after generalization.
 for(const char* route:{"app:3","source:HDMI1","999"}){
  NativeSession s(emit);s.start(true);s.select(route,0);assert(s.state()==NativeSession::Blocked);
 }
 for(const char* route:{"app:3","source:HDMI1"}){
  NativeSession s(emit,100,[&](const std::string& id){return id==route;});s.start(true);
  assert(session_command(s,std::string("select ")+route,0,true));
  assert(events.back().detail==route);assert(s.selection()==route);
  s.admission(1,true,1);s.released(1,true,2);s.observation(1,"none",4,true,3);
  assert(events.back().action=="launch"&&events.back().detail==route);
  s.launched(1,true,4);s.observation(1,"42",5,true,5);assert(s.state()==NativeSession::Activating);
  s.tick(6);s.observation(1,route,6,true,7);assert(s.state()==NativeSession::Native);
  assert(events.back().detail==route);s.returned(1,route,1,true);assert(s.state()==NativeSession::Drawing);
 }
 for(unsigned mode=0;mode<5;mode++){
  NativeSession s(emit,100,[](const std::string& id){return id=="app:3";});s.start(true);
  s.select("app:3",0);s.admission(1,true,1);s.released(1,true,2);s.observation(1,"none",4,true,3);
  s.launched(1,true,4);s.observation(1,"app:3",5,true,5);
  s.returned(mode==0?2:1,mode==1?"42":"app:3",mode==2?0:1,mode!=3);
  if(mode<4)assert(s.state()==NativeSession::Blocked);
  else {s.select("app:3",6);s.admission(2,true,7);s.released(2,true,8);s.observation(2,"none",6,true,9);
   s.launched(2,true,10);s.observation(2,"app:3",7,true,11);s.returned(2,"app:3",1,true);
   assert(s.state()==NativeSession::Blocked);}
 }
 {NativeSession s(emit,100,[](const std::string&){return true;});s.start(true);s.select("app:3\\nlaunch",0);
  assert(s.state()==NativeSession::Blocked);}
 unsigned launches=0;for(const auto& e:events)if(e.action=="launch")++launches;
 assert(launches>=50);
}
'''


class NativeSessionTests(unittest.TestCase):
    def test_shared_cpp_lifecycle(self):
        compiler = shutil.which('c++')
        if not compiler:
            self.skipTest('C++ compiler required')
        with tempfile.TemporaryDirectory(dir=HERE) as directory:
            source = pathlib.Path(directory) / 'session.cpp'
            binary = pathlib.Path(directory) / 'session'
            source.write_text(FIXTURE)
            subprocess.run([compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-I' + str(HERE), str(source), '-o', str(binary)],
                           check=True, capture_output=True, timeout=30)
            subprocess.run([str(binary)], check=True, timeout=5)
