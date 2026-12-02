'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const {NavigationTrial}=require('./navigation-trial.cjs');
const images={png:{bytes:33,sha256:'a'.repeat(64),width:1920,height:1080},jpeg:{bytes:5,sha256:'b'.repeat(64)}};
function frame(step=0,revision=step+1){return {stage:'navigation-frame',generation:1,status:{page:step===0?0:step<=2?1:2,shortcut:0,index:0,idle:false,navigationStep:step,revision}};}
function ack(step,revision=step){return {...frame(step,revision),stage:'navigation-step',step};}
function fixture(){const sent=[],events=[];let admitted=0;return {sent,events,trial:new NavigationTrial(x=>sent.push(x),x=>events.push(x),100,{id:'1'.repeat(32),admit:()=>++admitted}),admissions:()=>admitted};}
function captureAck(f){return {type:'capture-ack',ok:true,request:f.trial.pending.request,images};}
function begin(f){f.trial.handle(frame());f.trial.tick(200,true);f.trial.acknowledge(captureAck(f),300,true);f.trial.tick(400,true);}
function apps(f){begin(f);for(let step=1;step<=4;++step){f.trial.handle(ack(step));f.trial.handle(frame(step));f.trial.tick(400+step*100,true);}}
test('exact sequence waits for two positive bound capture acknowledgments and fresh redraws',()=>{
 const f=fixture();apps(f);
 assert.deepEqual(f.sent,['ui-navigation 1 1 1 1\n','ui-navigation 1 2 1 0\n','ui-navigation 1 3 4 1\n','ui-navigation 1 4 4 0\n']);
 assert.equal(f.trial.tick(24000,true),false);assert.equal(f.trial.captures.length,1);
 assert.equal(f.trial.pending.request.page,2);assert.equal(f.trial.pending.request.step,4);
 f.trial.acknowledge(captureAck(f),24001,true);assert.equal(f.trial.tick(24002,true),true);
 assert.equal(f.trial.captures.length,2);assert.equal(f.admissions(),9);
});
test('delayed reader cannot navigate on elapsed hold time; missing capture ack times out',()=>{
 const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);
 assert.equal(f.trial.tick(23000,true),false);assert.deepEqual(f.sent,[]);
 assert.throws(()=>f.trial.tick(25200,true),/acknowledgment timeout/);
 assert.throws(()=>f.trial.acknowledge(captureAck(f),25200,true),/timeout/);
});
test('no zero capture receipt success after any elapsed duration',()=>{
 const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);
 for(const now of [25200,45000,65100])assert.throws(()=>f.trial.tick(now,true),/timeout/);
 assert.equal(f.trial.done,false);assert.equal(f.trial.captures.length,0);assert.deepEqual(f.sent,[]);
});
test('failed, wrong phase, generation, step, request and revision acknowledgments rejected',()=>{
 for(const change of [{ok:false},{request:{phase:'apps'}},{request:{generation:2}},{request:{step:4}},{request:{requestId:'2'.repeat(32)+':dock'}},{request:{minDisplayedRevision:99}},{images:{}}]){
  const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);const a=captureAck(f);
  assert.throws(()=>f.trial.acknowledge({...a,...change,request:{...a.request,...change.request}},300,true),/acknowledgment|image receipt/);
  assert.deepEqual(f.sent,[]);
 }
});
test('duplicate and stale previous-phase acknowledgments rejected, including after completion',()=>{
 const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);const old=captureAck(f);
 f.trial.acknowledge(old,300,true);assert.throws(()=>f.trial.acknowledge(old,301,true),/unexpected/);
 const g=fixture();apps(g);assert.throws(()=>g.trial.acknowledge(old,900,true),/mismatch/);
 const last=captureAck(g);g.trial.acknowledge(last,900,true);g.trial.tick(901,true);
 assert.throws(()=>g.trial.acknowledge(last,902,true),/unexpected/);
});
test('clock/artwork redraws allow only a minimum displayed revision, not exact pixels',()=>{
 const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);const a=captureAck(f);
 f.trial.handle(frame(0,12));assert.equal(a.request.minDisplayedRevision,1);
 f.trial.acknowledge(a,300,true);assert.equal(f.trial.captures.length,1);
 assert.throws(()=>f.trial.handle(frame(0,2)),/frame/);
});
test('view and ownership loss while capture pending fail',()=>{
 for(const event of [{stage:'focus-lost'},frame(4),{stage:'session',action:'phase',detail:'blocked'}]){
  const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);assert.throws(()=>f.trial.handle(event),/ownership|frame/);
 }
 const f=fixture();f.trial.handle(frame());f.trial.tick(200,true);assert.throws(()=>f.trial.acknowledge(captureAck(f),300,false),/owner/);
});
test('fresh redraw and matching receipt both required before each control',()=>{
 for(const redraw of ['none','same']){const f=fixture();begin(f);f.trial.handle(ack(1));if(redraw==='same')f.trial.handle(frame(1,1));
  assert.equal(f.trial.tick(500,true),false);assert.equal(f.sent.length,1);assert.throws(()=>f.trial.tick(3400,true),/timeout/);
 }
 const f=fixture();begin(f);assert.throws(()=>f.trial.tick(3400,true),/timeout/);
});
test('unexpected state, unsolicited steps and replay rejected',()=>{
 for(const change of [{generation:2},{status:{...frame().status,page:2}},{status:{...frame().status,shortcut:1}},{status:{...frame().status,index:1}},{status:{...frame().status,idle:true}}]){
  const f=fixture();assert.throws(()=>f.trial.handle({...frame(),...change}),/unexpected|Dock/);
 }
 const f=fixture();f.trial.handle(frame());assert.throws(()=>f.trial.handle(ack(1)),/receipt/);
 const g=fixture();apps(g);assert.throws(()=>g.trial.handle(ack(4)),/receipt/);
});
test('real launcher phase, total deadline and clock regression retained',()=>{
 const f=fixture();f.trial.handle({stage:'session',action:'phase',detail:'launcher',generation:1});
 assert.throws(()=>f.trial.handle({stage:'session',action:'phase',detail:'launcher',generation:2}),/ownership/);
 for(const now of [99,65100])assert.throws(()=>f.trial.tick(now,false),/timeout/);
});
test('navigation broker qualifier denies otherwise admissible Plex launch',()=>{
 const {NativeService}=require('../native_service.cjs');
 const lines=[],broker=new NativeService(line=>lines.push(line),{qualify:()=>false,now:()=>100});
 const hex=x=>Buffer.from(JSON.stringify(x)).toString('hex');
 broker.handle({stage:'session',action:'prepare',generation:1,detail:'42'});
 broker.handle({stage:'native-model-snapshot',generation:1,revision:0,policy:true,profileProvided:true,idleAppsStopped:true,
  currentHex:hex({sessionId:'1',sourceName:'dmp'}),statusHex:hex({appId:'AirPlayDaemon',appStatus:'started'})});
 assert.equal(lines.at(-1),'admit 1 0\n');assert.equal(broker.admitted,false);
});
