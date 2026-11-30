'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {fingerprint,sameStat,guardedRecord}=require('./system.cjs');
test('native baseline pins preserve vendor ownership without weakening staged runtime checks',t=>{
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'directfb-native-pin-'));t.after(()=>fs.rmSync(dir,{recursive:true,force:true}));
 const file=path.join(dir,'native');fs.writeFileSync(file,'vendor fixture');fs.chmodSync(file,0o666);
 const pin=fingerprint(file,false);assert.equal(pin.stat.uid,process.getuid());assert.equal(pin.sha256.length,64);assert.throws(()=>fingerprint(file));
 fs.chmodSync(file,0o600);assert.throws(()=>sameStat(pin.stat,fs.statSync(file)));
 if(process.getuid()!==0)assert.throws(()=>fingerprint(file),/root-owned/);
});
test('mapping rejection does not prevent stopping an identity-verified child',async()=>{
 const {EventEmitter}=require('node:events'),{PassThrough}=require('node:stream');const {startLoaderSession}=require('./loader_session.cjs');
 const child=new EventEmitter();child.pid=42;child.stdout=new PassThrough();child.stderr=new PassThrough();child.stdio=[null,child.stdout,child.stderr,new PassThrough(),new PassThrough()];let terms=0,grants=0;
 child.kill=s=>{assert.equal(s,'SIGTERM');terms++;return true;};child.stdio[4].on('data',()=>grants++);
 const record=guardedRecord(()=>{},new Set(['/allowed']),()=> '1000-2000 r-xp 0000 00:00 1 /unapproved\n');
 const session=await startLoaderSession({file:'/app',launcherFile:'/loader',env:{},durationMs:1000,executableHash:'a'.repeat(64),launcherHash:'b'.repeat(64),arm:async()=>{},record,inspect:()=>({pid:42,uid:0,startTime:'9',sha256:'a'.repeat(64)})},()=>{queueMicrotask(()=>child.emit('spawn'));return child;});
 child.stdio[3].write('ALVIDAA_LOADER_BEFORE_CTORS\n');await new Promise(r=>setImmediate(r));assert.equal(grants,0);assert.equal(terms,1);
 child.emit('exit',125,null);child.emit('close',125,null);assert.equal((await session.finished).phase,'aborted');
 assert.doesNotThrow(()=>record({phase:'waiting-for-exit',owner:'42:9:0'}));
});
