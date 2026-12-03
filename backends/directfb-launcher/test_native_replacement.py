"""Host-only replacement lifecycle checks; no native service calls."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
FAKE = '''typedef int DFBResult;
typedef int DFBDisplayLayerID;
typedef struct IDirectFB IDirectFB;
typedef struct IDirectFBSurface IDirectFBSurface;
struct DFBInputEvent {int type;int key_symbol;int key_code=0;int key_id=0;int flags=0;DFBInputEvent(int t,int s):type(t),key_symbol(s){}};
enum {DIEF_KEYCODE=8};
enum {DIET_KEYPRESS=1,DIET_KEYRELEASE,
DIKS_CURSOR_UP,DIKS_CURSOR_DOWN,DIKS_CURSOR_LEFT,DIKS_CURSOR_RIGHT,
DIKS_ENTER,DIKS_OK,DIKS_SELECT,DIKS_BACK,DIKS_HOME,DIKS_EXIT,DIKS_ESCAPE};
'''
FIXTURE = r'''
#define ALVIDAA_REPLACEMENT_TEST
#include "native_replacement.cpp"
#include <cassert>
#include <fcntl.h>
#include <sys/wait.h>
struct Release {TrialApplication* app;std::atomic<bool> done{false};int result=-9;};
static void* release_worker(void* p){auto* r=static_cast<Release*>(p);r->result=r->app->onReleaseResource();r->done=true;return nullptr;}
int main(){
 assert(graphics_groups[0]==3010&&graphics_groups[1]==3013);
 for(unsigned i=0;i<2;++i){
  struct stat device={};device.st_mode=S_IFCHR|0660;device.st_uid=0;device.st_gid=graphics_groups[i];
  assert(graphics_device_matches(i,device));assert(!graphics_device_matches(2,device));
  device.st_uid=311;assert(!graphics_device_matches(i,device));device.st_uid=0;
  device.st_gid=0;assert(!graphics_device_matches(i,device));device.st_gid=graphics_groups[i];
  device.st_mode=S_IFREG|0660;assert(!graphics_device_matches(i,device));
  device.st_mode=S_IFCHR|0600;assert(!graphics_device_matches(i,device));
 }
 {
  // Multi-model graphics device group resolution: MTK9602 (3010/3013/3016)
  struct stat fusion={},fb={},mali={};
  fusion.st_mode=S_IFCHR|0660;fusion.st_uid=0;fusion.st_gid=3010;
  fb.st_mode=S_IFCHR|0660;fb.st_uid=0;fb.st_gid=3013;
  mali.st_mode=S_IFCHR|0660;mali.st_uid=0;mali.st_gid=3016;
  gid_t g[3]={};size_t n=0;
  assert(resolve_graphics_groups(&fusion,&fb,&mali,g,n)&&n==3&&g[0]==3010&&g[1]==3013&&g[2]==3016);
  // MTK9655 (dfb 3038, no fb0, mali 3040)
  fusion.st_gid=3038;mali.st_gid=3040;
  assert(resolve_graphics_groups(&fusion,nullptr,&mali,g,n)&&n==2&&g[0]==3038&&g[1]==3040);
  // Deduplicates shared dfb group between fusion0 and fb0
  fb.st_gid=3038;
  assert(resolve_graphics_groups(&fusion,&fb,&mali,g,n)&&n==2&&g[0]==3038&&g[1]==3040);
  // Rejects low GID, wrong UID, missing fusion0, or invalid fb0
  fusion.st_gid=5;assert(!resolve_graphics_groups(&fusion,nullptr,nullptr,g,n));
  fusion.st_gid=3038;fb.st_uid=311;assert(!resolve_graphics_groups(&fusion,&fb,nullptr,g,n));
  assert(!resolve_graphics_groups(nullptr,nullptr,nullptr,g,n));
  // Allowlisted process name
  assert(!strcmp(resolve_process_name(nullptr),"hisenseUI"));
  assert(!strcmp(resolve_process_name("SystemUI"),"SystemUI"));
  assert(!strcmp(resolve_process_name("evil"),"hisenseUI"));
 }
 int output=open("/dev/null",O_WRONLY);assert(output>=0);assert(dup2(output,3)==3);if(output!=3)close(output);
 {
  TrialApplication app;
  for(unsigned cycle=0;cycle<20;++cycle){
   assert(app.accept_launcher_focus(0));assert(app.begin());assert(!app.resume_owned());
   Release release;release.app=&app;pthread_t thread;assert(!pthread_create(&thread,nullptr,release_worker,&release));
   while(!app.cancelled())usleep(1000);
   assert(!release.done);app.released();assert(!pthread_join(thread,nullptr));assert(release.result==0);
   assert(app.onResume("","")==0);assert(app.onGetFocus()==0);assert(!app.begin());
   assert(app.resume_owned());assert(!app.begin()); // fresh requestFocus is still required
  }
  assert(app.onDestroy("","")==0);assert(!app.resume_owned());assert(!app.begin());
 }
 {
  TrialApplication app;assert(!app.accept_launcher_focus(-1));assert(!app.begin());
  assert(!app.accept_launcher_focus(3));assert(!app.begin());
  assert(app.accept_launcher_focus(0));assert(app.begin()); // No onGetFocus callback needed for launcher.
  app.released();app.finish();assert(!app.accept_launcher_focus(0));assert(!app.begin());
 }
 for(int value=BOOTSTRAP;value<=UNREGISTERING;++value){
  int fds[2];assert(!pipe(fds));pid_t child=fork();assert(child>=0);
  if(!child){close(fds[0]);assert(dup2(fds[1],3)==3);close(fds[1]);phase=value;deadline(SIGALRM);}
  close(fds[1]);char line[128]={};assert(read(fds[0],line,sizeof(line)-1)>0);close(fds[0]);
  int status;assert(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==124);
  const char* names[]={"bootstrap","registration","focus-request","graphics","shutdown"};
  assert(strstr(line,"\"stage\":\"deadline\"")&&strstr(line,names[value]));
 }
 {
  TrialApplication app;assert(app.getName()=="launcher");assert(!app.begin());
  DFBInputEvent e={DIET_KEYPRESS,DIKS_CURSOR_RIGHT};assert(app.onKeyEvent(&e)==-1);assert(app.input(&e)==0);
  assert(app.onGetFocus()==0);assert(app.begin());assert(app.input(&e)==1);
  enum launcher_key key;int down;assert(app.next(&key,&down)==1&&key==LAUNCH_RIGHT&&down==1);
  assert(app.next(&key,&down)==0);
  Release release;release.app=&app;pthread_t thread;assert(!pthread_create(&thread,nullptr,release_worker,&release));
  while(!app.cancelled())usleep(1000);
  assert(!release.done);app.released();assert(!pthread_join(thread,nullptr));assert(release.done&&release.result==0);
  app.finish();assert(app.onDestroy("","")==0);assert(!app.begin());
 }
 {
  TrialApplication app;assert(app.onGetFocus()==0);assert(app.begin());app.finish();
  assert(app.onDestroy("","")==-1); // Missing cleanup must never be acknowledged.
 }
 {
  TrialApplication app;assert(app.onGetFocus()==0);assert(app.begin());
  DFBInputEvent e={DIET_KEYPRESS,DIKS_CURSOR_RIGHT};
  for(unsigned i=0;i<64;++i)assert(app.input(&e)==1);
  assert(app.input(&e)==0&&app.cancelled()); // No silent key loss/reordering.
 }
 {
  TrialApplication app;assert(app.onGetFocus()==0);assert(app.begin());
  Release release;release.app=&app;pthread_t thread;assert(!pthread_create(&thread,nullptr,release_worker,&release));
  assert(!pthread_join(thread,nullptr));assert(release.result==-1); // Bounded timeout without fake release.
  app.finish();
 }
 {
  TrialApplication app;DFBInputEvent e={DIET_KEYPRESS,DIKS_ENTER};
  assert(app.onGetFocus()==0);assert(app.onKeyEvent(&e)==-1);
  assert(app.begin());assert(app.onKeyEvent(&e)==0);
  enum launcher_key key;int down;assert(app.next(&key,&down)==1&&key==LAUNCH_SELECT&&down==1);
  e.type=DIET_KEYRELEASE;assert(app.onKeyEvent(&e)==0);assert(app.next(&key,&down)==1&&down==0);
  e.type=DIET_KEYPRESS;e.key_symbol=0;e.key_code=28;e.flags=0;
  assert(app.onKeyEvent(&e)==-1);e.flags=DIEF_KEYCODE;e.key_code=29;assert(app.onKeyEvent(&e)==-1);
  e.key_code=28;assert(app.onKeyEvent(&e)==0);assert(e.key_symbol==0);
  assert(app.next(&key,&down)==1&&key==LAUNCH_SELECT&&down==1);
  app.released();e.type=DIET_KEYPRESS;assert(app.onKeyEvent(&e)==-1);assert(app.input(&e)==0);
  assert(app.next(&key,&down)==0);
 }
 {
  int fds[2];assert(pipe(fds)==0);assert(dup2(fds[1],8)==8);close(fds[1]);
  capture_routes=true;capture_route("event","browser","lastsource","test-private");capture_routes=false;close(8);
  char text[4096]={};assert(read(fds[0],text,sizeof(text)-1)>0);close(fds[0]);
  assert(strstr(text,"746573742d70726976617465")&&!strstr(text,"test-private"));
 }
 {
  navigation_only=true;
  TrialApplication app;assert(app.accept_launcher_focus(0));assert(app.begin());
  for(int symbol:{DIKS_CURSOR_DOWN,DIKS_ENTER,DIKS_HOME,DIKS_BACK}){
   DFBInputEvent e={DIET_KEYPRESS,symbol};assert(app.input(&e)==0);assert(app.onKeyEvent(&e)==-1);
   e.type=DIET_KEYRELEASE;assert(app.input(&e)==0);assert(app.onKeyEvent(&e)==-1);
  }
  enum launcher_key key;int down;assert(!app.next(&key,&down));app.released();navigation_only=false;
 }
 stopping=0;{TrialApplication app;stop_signal(SIGTERM);assert(app.cancelled());assert(!app.begin());}stopping=0;
}
'''


class NativeReplacementTests(unittest.TestCase):
    def test_release_acknowledgements_and_owned_input(self):
        compiler = shutil.which('g++')
        if not compiler:
            self.skipTest('g++ required')
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'directfb.h').write_text('#pragma once\n' + FAKE)
            (root / 'fixture.cpp').write_text(FIXTURE)
            command = [compiler, '-std=c++11', '-Wall', '-Wextra', '-Werror',
                       '-Wno-unused-function', '-pthread', '-I' + str(root),
                       '-I' + str(HERE), str(root / 'fixture.cpp'), '-o', str(root / 'fixture')]
            result = subprocess.run(command, capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
            subprocess.run([str(root / 'fixture')], check=True, timeout=8)


if __name__ == '__main__':
    unittest.main()
