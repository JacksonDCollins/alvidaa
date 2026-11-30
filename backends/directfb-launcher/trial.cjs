'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const {statusProtocol}=require('./protocol.cjs');
const HASH=/^[a-f0-9]{64}$/;
function validatePlan(p){
 assert.equal(p?.format,'alvidaa-directfb-launcher-v1');
 assert.equal(p.profile,'55A7KAU-P1015-layer1');
 assert.ok(p.durationMs===0||(Number.isInteger(p.durationMs)&&p.durationMs>=100&&p.durationMs<=600000));
 assert.ok(Number.isInteger(p.stopTimeoutMs)&&p.stopTimeoutMs>=100&&p.stopTimeoutMs<=10000);
 assert.ok(Array.isArray(p.assets)&&p.assets.length>0&&p.assets.length<=2048);
 const hashes=new Map();
 const absolute=file=>typeof file==='string'&&path.posix.isAbsolute(file)&&path.posix.normalize(file)===file&&!/[\s\0]/.test(file);
 for(const a of p.assets){assert.ok(absolute(a.path)&&HASH.test(a.sha256)&&!hashes.has(a.path),'invalid asset pin');hashes.set(a.path,a.sha256);}
 for(const key of ['program','launcher','phoenix'])assert.ok(absolute(p[key])&&hashes.has(p[key]),'missing executable pin');
 assert.notEqual(p.program,p.launcher);
 assert.ok(Array.isArray(p.libDirs)&&p.libDirs.length>0&&p.libDirs.length<=16&&p.libDirs.every(absolute));
 for(const key of ['home','bootstrap','startgui','secureExec','renderer','directfb','fusion','wm','direct','configuration','preferences'])assert.ok(HASH.test(p.expected?.[key]||''),'missing native baseline');
 return hashes;
}
async function bounded(promise,ms,label){
 let timer;
 try{return await Promise.race([promise,new Promise((_,reject)=>{timer=setTimeout(()=>reject(Error(label)),ms);})]);}
 finally{clearTimeout(timer);}
}
async function runTrial(plan,signal,emit,ops){
 validatePlan(plan);
 let journal=null,session=null,result=null,failure=null,recoveryFailure=null,baseline=null;
 let frames=null,readyAt=null,lastSample=null,firstSample=null,started=null,finished=null,statusFault=false;
 const protocol=statusProtocol(plan.durationMs);
 const publish=message=>bounded(Promise.resolve().then(()=>emit(message)),2000,'owner report timed out');
 const record=value=>journal.record({kind:plan.format,baseline,...value});
 function checkCancel(){assert.ok(!signal.aborted,'owner cancelled');}
 try{
  checkCancel();await ops.prepare();checkCancel();
  journal=ops.acquire();baseline=ops.baseline();started=ops.now();
  record({phase:'armed'});await publish({type:'armed',directory:journal.directory});checkCancel();
  session=await ops.start({
   signal,arm:async()=>{checkCancel();ops.verify(baseline);},
   record:state=>record({phase:'process',process:state})
  });
  assert.ok(session.applicationPipe,'private status pipe missing');
  session.applicationPipe.on('data',data=>{try{protocol.feed(data,ops.now());}catch(error){failure ||= error.message;statusFault=true;}});
  session.applicationPipe.on('end',()=>{try{protocol.end();}catch(error){failure ||= error.message;statusFault=true;}});
  session.applicationPipe.on('error',()=>{failure ||= 'status pipe failed';statusFault=true;});
  while(session.state().alive){
   checkCancel();assert.ok(!failure,failure);ops.verify(baseline);
   const sample=await ops.sample(session);
   if(sample){
    if(firstSample===null)firstSample=sample;
    ops.validateSample(firstSample,lastSample,sample);lastSample=sample;
    if(frames===null||sample.at-frames.at>=1000){frames=sample;await publish({type:'sample',sample,status:protocol.state()});}
   }
   const time=ops.now();assert.ok(time>=started,'monotonic clock regressed');
   const status=protocol.state();
   // Independent pipes may deliver the frame before the queued main-entry record.
   if(status.frames&&session.state().enteredMain&&readyAt===null){readyAt=time;record({phase:'visible'});await publish({type:'visible',directory:journal.directory});}
   assert.ok(readyAt!==null||time-started<=15000,'first frame timed out');
   assert.ok(plan.durationMs===0||time-started<=plan.durationMs+20000,'session duration exceeded');
   if(session.state().failure)throw Error(session.state().failure);
   await ops.wait(50);
  }
  result=await bounded(session.finished,plan.stopTimeoutMs,'process completion timed out');
  assert.equal(result.phase,'completed',result.failure||'process failed');
  assert.ok(!failure,failure);
  assert.ok(protocol.successful(),'missing verified frame/cleanup receipt');
 }catch(error){failure ||= error.message;}
 finally{
  if(session&&session.state().alive){
   try{await bounded(session.stop('TRIAL_STOP'),plan.stopTimeoutMs,'stop request timed out');result=await bounded(session.finished,plan.stopTimeoutMs,'owned process did not exit');}
   catch(error){recoveryFailure=error.message;}
  }
  if(journal){
   try{
    assert.ok(!recoveryFailure,recoveryFailure);assert.ok(baseline,'native baseline unavailable');
    assert.ok(!session||!session.state().alive,'owned process still alive');
    if(session?.state().enteredMain)assert.ok(!statusFault&&protocol.state().closed&&protocol.state().done?.cleanup===true,'native cleanup receipt unverified');
    ops.verify(baseline);await bounded(Promise.resolve().then(()=>ops.verifyRestored(baseline)),plan.stopTimeoutMs,'native restoration timed out');
    ops.cleanup();finished=ops.now();
    record({phase:failure?'aborted':'completed',failure,processResult:result,status:protocol.state(),started,finished});
    journal.release();
   }catch(error){recoveryFailure ||= error.message;try{record({phase:'recovery-blocked',failure,recoveryFailure});}catch{/* Keep the existing lease even if storage is unavailable. */}}
  }
  if(!journal){try{ops.cleanup();}catch(error){failure ||= error.message;}}
 }
 return {phase:recoveryFailure?'recovery-blocked':failure?'aborted':'completed',failure,recoveryFailure,
  directory:journal?.directory||null,readyAt,started,finished,status:protocol.state(),lastSample};
}
module.exports={validatePlan,bounded,runTrial};
