'use strict';
const test=require('node:test');const assert=require('node:assert/strict');const {PassThrough}=require('node:stream');
const {runTrial,validatePlan}=require('./trial.cjs');const {statusProtocol}=require('./protocol.cjs');const {mappedCode,sameStat}=require('./system.cjs');
function plan(){return {format:'alvidaa-directfb-launcher-v1',profile:'55A7KAU-P1015-layer1',durationMs:200,stopTimeoutMs:100,program:'/stage/app',launcher:'/stage/loader',phoenix:'/node',libDirs:['/lib'],assets:['/stage/app','/stage/loader','/node'].map((path,i)=>({path,sha256:String(i+1).repeat(64)})),expected:Object.fromEntries(['home','bootstrap','startgui','secureExec','renderer','directfb','fusion','wm','direct','configuration','preferences'].map(k=>[k,'a'.repeat(64)]))};}
async function fixture(mode){
 const controller=new AbortController(),events=[];let time=0,alive=false,resolveFinished,session,released=false,checks=0,frameCount=0,finishResult=null;
 const pipe=new PassThrough(),finished=new Promise(resolve=>{resolveFinished=resolve;});
 pipe.on('end',()=>resolveFinished(finishResult));
 function finish(ok=true){if(!alive)return;alive=false;finishResult={phase:ok?'completed':'aborted',failure:ok?null:'CANCELLED'};if(mode!=='no-receipt')pipe.end(`DONE 0 ${frameCount} 150 ${mode==='cleanup-failed'?0:1}\n`);else pipe.end();}
 const ops={
  now:()=>time,prepare:()=>{events.push('prepare');if(mode==='bad-pin')throw Error('pin changed');},
  acquire:()=>{events.push('acquire');if(mode==='locked')throw Error('lock exists');return {directory:'/journal',record:s=>{events.push(s.phase);if(mode==='journal'&&s.phase==='completed')throw Error('disk failed');},release:()=>{released=true;events.push('release');}};},
  baseline:()=>({services:{home:'1:2'},fusion:['1']}),
  verify:()=>{checks++;if(mode==='service'&&checks>2)throw Error('protected service changed');},
  verifyRestored:()=>{if(mode==='fusion')throw Error('unknown Fusion member');},
  cleanup:()=>events.push('cleanup'),
  start:async options=>{await options.arm();alive=true;session={applicationPipe:pipe,child:{pid:42},state:()=>({alive,enteredMain:true,failure:null}),finished,
   stop:async()=>{events.push('stop');if(mode==='stuck')return;finish(false);}};return session;},
  sample:async()=>({at:time,child:{cpuTicks:time},memory:{available:1}}),
  validateSample:()=>{if(mode==='counter')throw Error('counter invalid');},
  wait:async()=>{time+=50;if(time===50){if(mode==='protocol')pipe.write('FRAME 9\n');else if(mode!=='startup'){pipe.write('FRAME 1\n');frameCount=1;}if(mode==='cancel'||mode==='stuck')controller.abort();}
   if(mode==='unlimited'){if(time===100)time=1200000;else if(time>1200000)finish();}
   else if(time>=150&&mode!=='startup'&&mode!=='stuck')finish();
   if(mode==='startup')time+=16000;
   await new Promise(resolve=>setImmediate(resolve));}
 };
 const configuration=plan();if(mode==='unlimited')configuration.durationMs=0;
 const result=await runTrial(configuration,controller.signal,async message=>{events.push(message.type);if(mode==='owner-report'&&message.type==='visible')throw Error('owner gone');},ops);
 return {result,events,released};
}
test('interactive trial survives the previous duration limit',async()=>{const f=await fixture('unlimited');assert.equal(f.result.phase,'completed');assert.ok(f.result.finished>1200000&&f.released);});
test('validated completion requires private frame/cleanup records and native restoration',async()=>{const f=await fixture('ok');assert.equal(f.result.phase,'completed');assert.ok(f.released);assert.equal(f.result.status.frames,1);assert.ok(f.events.indexOf('cleanup')<f.events.indexOf('release'));});
for(const mode of ['bad-pin','locked','counter','cancel','startup','owner-report'])test(mode+' cannot report success',async()=>{const f=await fixture(mode);assert.equal(f.result.phase,'aborted');if(!['bad-pin','locked'].includes(mode))assert.ok(f.released);});
for(const mode of ['stuck','service','fusion','journal','protocol','no-receipt','cleanup-failed'])test(mode+' retains the recovery lease',async()=>{const f=await fixture(mode);assert.equal(f.result.phase,'recovery-blocked');assert.equal(f.released,false);});
test('plan rejects unpinned executables, traversal, wrong profile and excess duration',()=>{
 for(const mutate of [p=>p.program='/other',p=>p.assets.push({...p.assets[0]}),p=>p.libDirs=['/lib/../other'],p=>p.profile='other',p=>p.durationMs=600001,p=>delete p.expected.preferences]){const p=plan();mutate(p);assert.throws(()=>validatePlan(p));}
});
test('status parser handles chunk boundaries and refuses forgery/truncation',()=>{
 const p=statusProtocol(200);p.feed(Buffer.from('FRA'),1);p.feed(Buffer.from('ME 1\nDONE 0 1 100 1\n'),2);p.end();assert.ok(p.successful());
 for(const text of ['FRAME 2\n','FRAME 1\nFRAME 1\n','DONE 0 1 1 1\n','FRAME 1\nDONE 0 1 999999 1\n','FRAME 1\nDONE 0 1 1 1\nFRAME 2\n','unknown\n','\xff']){assert.throws(()=>statusProtocol(200).feed(Buffer.from(text,'latin1'),0));}
 const truncated=statusProtocol(200);truncated.feed(Buffer.from('FRAME '),0);assert.throws(()=>truncated.end());
 const missing=statusProtocol(200);missing.end();assert.equal(missing.successful(),false);
});
test('unknown executable maps and replaced file metadata fail closed',()=>{
 assert.deepEqual(mappedCode('1000-2000 r-xp 0000 00:00 1 /lib/libc.so\n2000-3000 r-xp 0000 00:00 0 [vdso]\n'),['/lib/libc.so']);
 for(const line of ['1000-2000 rwxp 0000 00:00 0','1000-2000 r-xp 0000 00:00 1 /lib/gone (deleted)','garbage'])assert.throws(()=>mappedCode(line));
 assert.throws(()=>sameStat({ino:1},{ino:2}));
});
module.exports={plan};
