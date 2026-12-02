'use strict';
// Executes the actual bootstrap and takeover navigation/admission seam in a VM.
// All process/identity/memory inputs are host fixtures; no vendor or device code.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),{EventEmitter}=require('node:events');
const source=name=>fs.readFileSync(path.join(__dirname,name),'utf8');
function fixture({navigation=true,interactive=false}={}){
 const output=[],sent=[],accepted=[];let scheduled;
 const stdin=new EventEmitter();stdin.setEncoding=()=>{};stdin.pause=()=>{stdin.paused=true;};
 const process={stdin,stdout:new EventEmitter(),memoryUsage:()=>({rss:0}),resourceUsage:()=>({maxRSS:0}),exit:()=>{throw Error('fixture exit');}};
 const context=vm.createContext({process,console:{log:x=>output.push(JSON.parse(x))},require,Date:{now:()=>context.now},setImmediate:fn=>{scheduled=fn;},now:100,memory:300000,owned:true,sent,accepted});context.global=context;
 const takeover=source('takeover.cjs');
 const memory=takeover.slice(takeover.indexOf('function admitMemory('),takeover.indexOf('function identity('));
 const seam=takeover.slice(takeover.indexOf('  let navigation=null,'),takeover.indexOf('  const ended=new Promise'));
 const script=`const fs={readFileSync:()=> 'MemAvailable: '+global.memory+' kB'},crypto=require('node:crypto');
 const data={navigationOnly:${navigation},navigationTrial:${JSON.stringify(source('navigation-trial.cjs'))}};
 const emit=x=>console.log(JSON.stringify(x));${memory}
 let ready=true,registered=true,firstFrame=1,closed=false,nativeDrawing=true;
 const childId={pid:1},child={pid:1,stdio:{6:{writable:true,write:line=>global.sent.push(line)}}};
 const identity=()=>global.owned?childId:null,same=(a,b)=>a===b,baseline=()=>[],originals=[];
 ${seam}
 global.trial=navigation;global.isOwned=navigationOwned;
 global.tick=()=>{if(global.__fmtvHostGone())throw Error('capture host disconnected/failed');
  if(navigation.tick(Date.now(),navigationOwned()))emit({stage:'navigation-completed',captures:navigation.captures});};`;
 const upload="module.exports.Upload=class{begin(){return Promise.resolve()}accept(m){if(m.type!=='end')throw Error('bad upload');global.accepted.push(m.type)}end(){}fail(){}}";
 vm.runInContext(source('fmtv-bootstrap.cjs'),context);
 const send=message=>stdin.emit('data',JSON.stringify(message)+'\n');
 send({script,upload,interactive,navigationOnly:navigation});scheduled();send({type:'end'});
 return {context,output,sent,stdin,send,frame:(step=0,revision=step+1)=>context.trial.handle({stage:'navigation-frame',generation:1,status:{page:step===0?0:step<=2?1:2,shortcut:0,index:0,idle:false,navigationStep:step,revision}}),tick:now=>{context.now=now;context.tick();},ack:()=>({type:'capture-ack',ok:true,request:context.trial.pending.request,images:{png:{bytes:33,width:1920,height:1080,sha256:'a'.repeat(64)},jpeg:{bytes:5,sha256:'b'.repeat(64)}}})};
}
module.exports={fixture};
if(require.main===module){
 const test=require('node:test'),assert=require('node:assert/strict');
 test('real bootstrap post-upload ack advances takeover only after capture; delayed reader stays Dock',()=>{
  const f=fixture();f.frame();f.tick(200);f.tick(23000);assert.equal(f.sent.length,0);
  f.send(f.ack());assert.equal(f.output.at(-1).stage,'navigation-capture-accepted');f.tick(23001);assert.equal(f.sent.length,1);
 });
 test('real bootstrap absent/failure/late/wrong-phase/replayed acks fail boundedly',()=>{
  for(const variant of ['missing','failure','late','phase','replay']){
   const f=fixture();f.frame();f.tick(200);const ack=f.ack();
   if(variant==='missing'){assert.throws(()=>f.tick(25200),/timeout/);continue;}
   if(variant==='failure')ack.ok=false;
   if(variant==='late')f.context.now=25200;
   if(variant==='phase')ack.request={...ack.request,phase:'apps'};
   f.send(ack);if(variant==='replay')f.send(ack);
   assert.equal(f.output.at(-1).stage,'upload-error');assert.equal(f.context.__fmtvHostGone(),true);
   assert.throws(()=>f.tick(25300),/disconnected\/failed/);assert.equal(f.sent.length,0);
  }
 });
 test('transport disconnect and oversized/unknown post-upload controls fail navigation',()=>{
  for(const variant of ['disconnect','oversize','unknown']){
   const f=fixture();f.frame();f.tick(200);
   if(variant==='disconnect')f.stdin.emit('end');
   else if(variant==='oversize')f.stdin.emit('data','x'.repeat(131073));
   else f.send({type:'heartbeat'});
   assert.equal(f.context.__fmtvHostGone(),true);assert.throws(()=>f.tick(300),/disconnected\/failed/);
  }
 });
 test('actual takeover renderer floor checked immediately before controls and capture acceptance',()=>{
  for(const when of ['request','control','accept']){
   const f=fixture();f.frame();if(when!=='request')f.tick(200);
   if(when==='control')f.send(f.ack());
   f.context.memory=196607;
   if(when==='accept'){f.send(f.ack());assert.equal(f.output.at(-1).stage,'upload-error');assert.match(f.output.at(-1).message,/memory floor/);}
   else assert.throws(()=>f.tick(300),/memory floor/);
   assert.equal(f.sent.length,0);
  }
 });
 test('capture acknowledgment cannot succeed after native ownership loss',()=>{
  const f=fixture();f.frame();f.tick(200);f.context.owned=false;f.send(f.ack());
  assert.equal(f.output.at(-1).stage,'upload-error');assert.match(f.output.at(-1).message,/owner/);
 });
 test('ordinary upload EOF and interactive heartbeat/stop semantics unchanged',()=>{
  const normal=fixture({navigation:false});normal.stdin.emit('end');assert.equal(normal.context.__fmtvHostGone(),false);
  const interactive=fixture({navigation:false,interactive:true});interactive.send({type:'heartbeat'});assert.equal(interactive.context.__fmtvHostGone(),false);
  interactive.send({type:'stop'});assert.equal(interactive.context.__fmtvStopRequested(),true);
  interactive.stdin.emit('end');assert.equal(interactive.context.__fmtvHostGone(),true);
 });
}
