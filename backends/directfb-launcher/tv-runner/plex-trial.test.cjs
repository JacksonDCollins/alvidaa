'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {PlexTrial}=require('./plex-trial.cjs');
const {NativeService}=require('../native_service.cjs');
const messages=require('../native_app_message.cjs');
const hex=v=>Buffer.from(typeof v==='string'?v:JSON.stringify(v)).toString('hex');
// Explicit host fixtures, never live vendor evidence.
function fixture(target=0){
 let now=100,owned=true,revision=1;
 const commands=[],events=[];
 const broker=new NativeService(s=>commands.push(s),{qualify:()=>owned,now:()=>now,messages,allowExit:true});
 const trial=new PlexTrial(s=>commands.push(s),e=>events.push(e),now,{broker,admit:()=>assert.ok(owned)});
 const handle=e=>{broker.handle(e);trial.handle(e,now);};
 const session=(action,detail='',generation=1)=>handle({stage:'session',action,detail,generation});
 const view=(step=trial.step,app=null,index=trial.index)=>({revision:revision++,plexStep:step,page:step===0?0:step<=2?1:2,shortcut:0,index,idle:false,selectedApp:app===null?(step>=3?(index===target?'42':'other'+index):''):app});
 const frame=(generation=1,status=view())=>handle({stage:'plex-trial-frame',generation,status});
 const tick=(delta=100)=>{now+=delta;return trial.tick(now,owned);};
 const input=()=>{frame();tick();const step=trial.sent;handle({stage:'plex-trial-step',generation:1,step,evidence:'injected-test-input',status:view(step,null,trial.sentIndex)});};
 const model=(kind,revision,value,request=0)=>handle({stage:'native-model-event',kind,revision,valueHex:hex(value),request,code:0});
 const launchTime=100+100*(5+target*2),exitTime=launchTime+32000;
 const current={sessionId:String(launchTime),sourceName:'browser'},started={appId:'42',appStatus:'started'},stopped={appId:'42',appStatus:'stopped'},returned={sessionId:String(exitTime),sourceName:'None'};
 const snapshot=(revision,c=current,s=started)=>handle({stage:'native-model-snapshot',generation:1,revision,policy:true,profileProvided:true,idleAppsStopped:true,currentHex:hex(c),statusHex:hex(s)});
 function native(){
  for(let i=0;i<5+target*2;i++)input(); // Explicit host navigation fixtures.
  session('prepare','42');snapshot(3,{sessionId:'90_NotUpdateLastSource',sourceName:'dmp'},stopped);
  session('state');snapshot(3,{sessionId:'90_NotUpdateLastSource',sourceName:'dmp'},stopped);
  session('launch','42');handle({stage:'native-model-submitted',generation:1,request:7});
  model(0,4,current);model(1,5,started);session('state');snapshot(5);session('wait-return','42');
  assert.equal(broker.failed,false);assert.equal(broker.native,true);
 }
 function exit(){
  tick(32000);assert.equal(commands.at(-1),'model-exit-snapshot 1\n');snapshot(5);
  broker.appEvent({callback:'exit-profile',a:hex({type:'lastsource',sourceType:'physical',id:'HDMI3',name:'HDMI3'}),b:hex('HDMI3'),c:hex('1')});
  assert.equal(commands.at(-1),`model-exit 1 ${exitTime}\n`);handle({stage:'native-exit-submitted',generation:1,request:8});
 }
 function stop(omitRoute=false){
  if(!omitRoute)broker.appEvent({callback:'event',a:hex('browser'),b:hex('launcher'),c:hex({type:'AppStatus',source:'browser',status:'stopped',subAppId:'42',parentId:'206',exitway:'exitByApm'})});
  model(1,6,stopped);model(0,7,returned);model(2,8,'',8);
 }
 return {trial,broker,commands,events,session,view,frame,handle,tick,input,native,exit,stop,snapshot,returned,stopped,lose:()=>{owned=false;}};
}
test('finite Shell inputs + real broker joins require correlated native return and restored frame',()=>{
 const f=fixture(2);f.native();f.exit();f.stop();assert.equal(f.commands.at(-1),'model-return-snapshot 1\n');
 assert.equal(f.tick(),false);f.snapshot(8,f.returned,f.stopped);assert.equal(f.commands.at(-1),'model-return 1 8\n');
 assert.equal(f.tick(),false);f.session('phase','launcher',2);f.session('display','',2);assert.equal(f.tick(),false);f.frame(2);assert.equal(f.tick(),true);
 assert.equal(f.events.at(-1).stage,'plex-trial-completed');
 assert.equal(f.commands.filter(x=>x.startsWith('ui-plex-trial')).length,9);assert.equal(f.events.at(-1).status.index,2);
 assert.ok(!f.commands.some(x=>x.startsWith('ui-select')));
});
test('stock recovery, stopped state, or action ack alone never completes',()=>{
 const f=fixture();f.native();f.exit();f.stop(true);
 f.handle({stage:'stock-recovery',recovered:{ok:true}});assert.equal(f.tick(),false);assert.equal(f.broker.returnSent,false);
 assert.throws(()=>f.frame(2),/restored Plex view absent/);
 assert.equal(f.trial.deadline-f.trial.started,300000);
 assert.throws(()=>f.tick(f.trial.deadline),/timeout/);assert.equal(f.trial.done,false);
});
test('wrong app, wrong state, replay and ownership loss are rejected',()=>{
 let f=fixture();for(let i=0;i<4;i++)f.input();f.frame();f.tick();assert.throws(()=>f.handle({stage:'plex-trial-step',generation:1,step:5,evidence:'injected-test-input',status:f.view(5,'43')}),/unexpected Plex test input/);
 f=fixture();assert.throws(()=>f.frame(2),/restored Plex view/);
 f=fixture();f.input();assert.throws(()=>f.handle({stage:'plex-trial-step',generation:1,step:1,evidence:'injected-test-input',status:f.view(1)}),/unexpected Plex test input/);
 f=fixture();f.frame();f.lose();assert.throws(()=>f.tick(),/ownership lost/);assert.equal(f.commands.length,0);
 f=fixture();f.native();f.lose();assert.throws(()=>f.tick(32000),/ownership lost/);assert.equal(f.broker.exitRequested,false);
});
test('return without a restored app42 view or generation is refused',()=>{
 const f=fixture();f.native();f.exit();f.stop();f.snapshot(8,f.returned,f.stopped);f.session('phase','launcher',2);f.session('display','',2);
 assert.throws(()=>f.frame(2,f.view(5,'43')),/restored Plex view/);assert.equal(f.trial.done,false);
});
test('each Right pair requires fresh redraw, expected focus and one receipt per step',()=>{
 let f=fixture(2);for(let i=0;i<5;i++)f.input();
 assert.equal(f.trial.index,1);assert.equal(f.tick(100),false);
 assert.throws(()=>f.tick(3000),/receipt\/redraw timeout/);
 f=fixture(2);for(let i=0;i<4;i++)f.input();assert.throws(()=>f.frame(1,f.view(4,null,1)),/unexpected Plex focus/);
 f=fixture(2);for(let i=0;i<5;i++)f.input();assert.throws(()=>f.handle({stage:'plex-trial-step',generation:1,step:5,evidence:'injected-test-input',status:f.view(5)}),/unexpected Plex test input/);
});
test('supervisor traversal exhausts the catalog cap without selecting another app',()=>{
 const f=fixture(128);for(let i=0;i<258;i++)f.input();f.frame();
 assert.throws(()=>f.tick(),/traversal exhausted/);assert.equal(f.trial.finalStep,0);assert.equal(f.commands.length,258);
});
