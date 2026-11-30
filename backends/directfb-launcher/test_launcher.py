#!/usr/bin/env python3
"""Offline tests: no TV connections, uploads or display access."""

import os
import subprocess
import tempfile
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parent
ROOT = SOURCE.parents[1]
HEADERS = ROOT / 'firmware/55a7kau-09.09o/linux-gui-recon/vendor-source'


class LauncherTests(unittest.TestCase):
    def compile(self, directory, names, extra=()):
        binary = Path(directory) / 'test'
        subprocess.run(['cc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                        '-I' + str(SOURCE), '-I' + str(HEADERS / 'include'),
                        '-I' + str(HEADERS / 'lib'), *map(str, names), *extra,
                        '-o', str(binary)], check=True, capture_output=True, text=True)
        return binary

    def test_navigation(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'model_test.c'
            source.write_text('''#include "model.h"
#include <assert.h>
static int press(struct launcher_model *m,enum launcher_key k){int changed=launcher_key(m,k,1);launcher_key(m,k,0);return changed;}
int main(void){
struct launcher_model m={0};assert(!press(&m,LAUNCH_UP));assert(!press(&m,LAUNCH_LEFT));
assert(launcher_key(&m,LAUNCH_RIGHT,1));assert(m.selected==1);
assert(!launcher_key(&m,LAUNCH_RIGHT,1));assert(m.selected==1);
launcher_unfocus(&m);assert(press(&m,LAUNCH_RIGHT));assert(m.selected==2);
assert(!press(&m,LAUNCH_RIGHT));assert(press(&m,LAUNCH_DOWN));assert(m.selected==5);
assert(press(&m,LAUNCH_SELECT));assert(m.exiting);
m=(struct launcher_model){0};assert(press(&m,LAUNCH_SELECT));assert(m.notice&&!m.exiting);
assert(press(&m,LAUNCH_DOWN));assert(!m.notice&&m.selected==3);
assert(press(&m,LAUNCH_BACK));assert(m.exiting);
assert(!launcher_key(&m,LAUNCH_KEY_COUNT,1));assert(!launcher_key(&m,(enum launcher_key)-1,1));
return 0;}''')
            binary = self.compile(directory, [source, SOURCE / 'model.c'])
            subprocess.run([binary], check=True, timeout=10)

    def test_window_and_rendering(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = self.compile(directory, [SOURCE / n for n in ['test_window.c', 'model.c', 'window.c', 'draw.c']])
            subprocess.run([binary], check=True, timeout=15)

    def test_process_boundary(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / 'gate_test.c'
            source.write_text('''#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
extern int alvidaa_loader_prepare_client(void);
static void *thread(void *p){return p;}
int main(void){assert(alvidaa_loader_prepare_client());
errno=0;assert(fork()==-1&&errno==EPERM);
char *args[]={"true",0};errno=0;execv("/bin/true",args);assert(errno==EPERM);
pthread_t t;assert(!pthread_create(&t,0,thread,0));assert(!pthread_join(t,0));return 0;}''')
            binary = self.compile(directory, [source, SOURCE / 'process_gate.c'], ['-pthread'])
            subprocess.run([binary], check=True, timeout=10)

    def test_unguarded_start_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            sources = [SOURCE / n for n in ['main.c', 'model.c', 'draw.c', 'window.c', 'process_gate.c']]
            sources.append(ROOT / 'backends/directfb-launcher/loader_gate.c')
            binary = self.compile(directory, sources, ['-ldl'])
            env = {k: v for k, v in os.environ.items() if not k.startswith('ALVIDAA_')}
            result = subprocess.run([binary, '--duration-ms', '100'], env=env, capture_output=True, timeout=10)
            self.assertEqual(result.returncode, 125)
            self.assertNotIn(b'ALVIDAA_LAUNCHER_FRAME', result.stdout)

    def test_real_process_protocol_with_emulated_directfb(self):
        # Only this temporary host fixture wraps geteuid and the vendor API.
        # Production ARM builds never use these linker flags or shim sources.
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            shim = directory / 'vendor.c'
            shim.write_text('''#define main mock_window_tests
#include "test_window.c"
#undef main
#include <sys/types.h>
uid_t __wrap_geteuid(void){return 0;}
static DFBResult root_release(IDirectFB *p){assert(p==&root);closed();return DFB_OK;}
static const char *version(unsigned a,unsigned b,unsigned c){assert(a==1&&b==4&&c==2);return 0;}
static DFBResult init(int *argc,char ***argv){(void)argc;mock_window_tests(1,*argv);reset();root.Release=root_release;return DFB_OK;}
static DFBResult option(const char *name,const char *value){(void)name;(void)value;return DFB_OK;}
static DFBResult create(IDirectFB **out){*out=&root;return DFB_OK;}
void *__wrap_dlopen(const char *name,int flags){(void)flags;assert(!strcmp(name,"/mslib/libdirectfb-1.4.so.0.2.0"));return &root;}
void *__wrap_dlsym(void *handle,const char *name){assert(handle==&root);if(!strcmp(name,"DirectFBCheckVersion"))return (void*)version;if(!strcmp(name,"DirectFBInit"))return (void*)init;if(!strcmp(name,"DirectFBSetOption"))return (void*)option;if(!strcmp(name,"DirectFBCreate"))return (void*)create;return 0;}
''')
            sources = [SOURCE / n for n in ['main.c', 'model.c', 'draw.c', 'window.c', 'process_gate.c']]
            sources += [ROOT / 'backends/directfb-launcher/loader_gate.c', shim]
            binary = self.compile(directory, sources, ['-ldl', '-Wl,--wrap=geteuid', '-Wl,--wrap=dlopen', '-Wl,--wrap=dlsym'])
            app = directory / 'app'
            binary.rename(app)
            uid = directory / 'uid.c'
            uid.write_text('#include <sys/types.h>\nuid_t __wrap_geteuid(void){return 0;}\n')
            loader = self.compile(directory, [ROOT / 'backends/directfb-launcher/loader_exec.c', uid], ['-Wl,--wrap=geteuid'])
            script = directory / 'integration.cjs'
            script.write_text('''const fs=require('fs'),crypto=require('crypto'),assert=require('assert/strict');
const root=process.argv[2],app=process.argv[3],loader=process.argv[4];
const {startLoaderSession}=require(root+'/backends/directfb-launcher/loader_session.cjs');
const {statusProtocol}=require(root+'/backends/directfb-launcher/protocol.cjs');
const hash=f=>crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex');
(async()=>{const protocol=statusProtocol(100),states=[];
const session=await startLoaderSession({file:app,launcherFile:loader,executableHash:hash(app),launcherHash:hash(loader),args:['--duration-ms','100'],env:process.env,durationMs:5000,applicationPipe:true,
arm:async()=>{},record:async s=>states.push(s.phase),inspect:pid=>{try{const stat=fs.readFileSync('/proc/'+pid+'/stat','utf8');return {pid,uid:0,startTime:stat.slice(stat.lastIndexOf(')')+2).split(/\\s+/)[19],sha256:hash('/proc/'+pid+'/exe')};}catch{return null;}}});
session.applicationPipe.on('data',b=>protocol.feed(b,Date.now()));session.applicationPipe.on('end',()=>protocol.end());
const result=await session.finished;assert.equal(result.phase,'completed',JSON.stringify(result));assert.ok(protocol.successful());assert.ok(states.includes('before-constructors')&&states.includes('main'));console.log('Real process/gate/fd5 integration passed with emulated vendor ABI');})().catch(e=>{console.error(e);process.exitCode=1;});
''')
            subprocess.run(['node', str(script), str(ROOT), str(app), str(loader)], check=True, timeout=15)


if __name__ == '__main__':
    unittest.main()
