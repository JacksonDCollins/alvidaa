'use strict';
const test=require('node:test');const assert=require('node:assert/strict');const {EventEmitter}=require('node:events');const {PassThrough}=require('node:stream');
const {launch}=require('./cli.cjs');const {summarize}=require('./summarize.cjs');
function plan(){return {format:'alvidaa-directfb-launcher-v1',profile:'55A7KAU-P1015-layer1',durationMs:100,stopTimeoutMs:100,program:'/app',launcher:'/loader',phoenix:'/node',libDirs:['/lib'],assets:['/app','/loader','/node'].map((path,i)=>({path,sha256:String(i+1).repeat(64)})),expected:Object.fromEntries(['home','bootstrap','startgui','secureExec','renderer','directfb','fusion','wm','direct','configuration','preferences'].map(k=>[k,'a'.repeat(64)]))};}
function childFixture(mode){
 const sent=[];let disconnected=false;
 const child=new EventEmitter();child.connected=true;child.stdout=new PassThrough();child.stderr=new PassThrough();child.unref=()=>{};child.disconnect=()=>{disconnected=true;child.connected=false;};
 child.send=(message,done)=>{sent.push(message);done?.();setImmediate(()=>{
  if(message.type==='init')child.emit('message',{type:'armed'});
  if(message.type==='start'&&mode!=='hang'){
   if(mode!=='missing')child.emit('message',{type:'result',result:{phase:'completed'}});
   child.connected=false;child.emit('close',mode==='bad-exit'?1:0,null);
  }
  if(message.type==='cancel'&&mode!=='hang'){child.emit('message',{type:'result',result:{phase:'aborted'}});child.connected=false;child.emit('close',1,null);}
 });};
 return {spawn:(_file,args,options)=>{assert.deepEqual(args,['--worker']);assert.equal(options.detached,false);return child;},child,sent,disconnected:()=>disconnected};
}
test('owner acknowledges arming and requires successful guardian exit',async()=>{const f=childFixture('ok');assert.equal((await launch(plan(),new AbortController().signal,()=>{},f.spawn)).phase,'completed');assert.ok(f.sent.some(x=>x.type==='start'));});
for(const mode of ['missing','bad-exit'])test(mode+' is never success',async()=>{const f=childFixture(mode);assert.equal((await launch(plan(),new AbortController().signal,()=>{},f.spawn)).phase,'recovery-blocked');});
test('owner callback failure cancels by private IPC',async()=>{const f=childFixture('cancel');const result=await launch(plan(),new AbortController().signal,()=>{throw Error('owner gone');},f.spawn);assert.equal(result.phase,'aborted');assert.ok(f.sent.some(x=>x.type==='cancel'));});
test('unresponsive guardian is bounded and not killed by a guessed PID',async()=>{const f=childFixture('hang'),controller=new AbortController();const done=launch(plan(),controller.signal,()=>controller.abort(),f.spawn);assert.equal((await done).phase,'recovery-blocked');assert.ok(f.disconnected());});
test('interactive owner has no session deadline but retains the heartbeat watchdog',async t=>{
 t.mock.timers.enable({apis:['setTimeout']});const f=childFixture('hang'),p=plan();p.durationMs=0;
 const done=launch(p,new AbortController().signal,()=>{},f.spawn);await new Promise(resolve=>setImmediate(resolve));
 for(let n=0;n<100;n++){t.mock.timers.tick(20000);f.child.emit('message',{type:'sample'});}
 assert.equal(f.disconnected(),false);assert.ok(!f.sent.some(m=>m.type==='cancel'));
 t.mock.timers.tick(30001);assert.equal((await done).phase,'recovery-blocked');assert.ok(f.disconnected());
});
test('summary rejects missing results and distinguishes failed recovery',()=>{
 assert.throws(()=>summarize(''),/missing final/);assert.throws(()=>summarize('not-json'),/invalid/);
 const sample={type:'sample',sample:{at:10,ticksPerSecond:100,child:{pid:3,startTime:'4',rss:1024,cpuTicks:5},memory:{available:2048}}};
 const result={type:'result',result:{phase:'completed',started:1,status:{closed:true,frames:1,firstFrameAt:3,done:{result:0,cleanup:true}}}};
 const text=[sample,result].map(x=>JSON.stringify(x)).join('\n');const summary=summarize(text);assert.equal(summary.accepted,true);assert.equal(summary.firstFrameObservedMs,2);assert.equal(summary.peakApplicationRss,1024);
 result.result.phase='recovery-blocked';result.result.recoveryFailure='unknown Fusion';assert.equal(summarize(JSON.stringify(result)).accepted,false);
 assert.throws(()=>summarize(text+'\n'+JSON.stringify(sample)),/after final/);
});
