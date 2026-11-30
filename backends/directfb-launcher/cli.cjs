#!/usr/bin/env node
'use strict';
const assert=require('node:assert/strict');const fs=require('node:fs');const cp=require('node:child_process');
const {validatePlan,bounded,runTrial}=require('./trial.cjs');const {systemOps}=require('./system.cjs');
function readPlan(file){const s=fs.lstatSync(file);assert.ok(s.isFile()&&!s.isSymbolicLink()&&s.size<=1024*1024);let plan;try{plan=JSON.parse(fs.readFileSync(file,'utf8'));}catch{throw Error('Invalid plan JSON');}validatePlan(plan);return plan;}
async function worker(){
 assert.equal(process.getuid(),0);assert.equal(typeof process.send,'function','private owner IPC required');
 const controller=new AbortController();
 for(const name of ['SIGTERM','SIGINT','SIGHUP'])process.on(name,()=>controller.abort());
 process.on('disconnect',()=>controller.abort());process.on('message',m=>{if(m?.type==='cancel')controller.abort();});
 const initial=await bounded(new Promise(resolve=>process.once('message',resolve)),5000,'missing owner plan');assert.equal(initial?.type,'init');
 async function emit(message){
  assert.ok(process.connected&&!controller.signal.aborted,'owner disconnected');
  if(message.type==='armed'){
   let dispose=()=>{};
   try{await bounded(new Promise((resolve,reject)=>{
    const onMessage=m=>{if(m?.type==='start'){clean();resolve();}};
    const onAbort=()=>{clean();reject(Error('owner cancelled'));};
    const clean=()=>{process.off('message',onMessage);controller.signal.removeEventListener('abort',onAbort);};
    dispose=clean;process.on('message',onMessage);controller.signal.addEventListener('abort',onAbort,{once:true});
    process.send(message,error=>{if(error){clean();reject(error);}});
   }),1500,'start acknowledgement timed out');}finally{dispose();}
  }else await new Promise((resolve,reject)=>process.send(message,error=>error?reject(error):resolve()));
 }
 const result=await runTrial(initial.plan,controller.signal,emit,systemOps(initial.plan));
 if(process.connected)await bounded(new Promise(resolve=>process.send({type:'result',result},()=>resolve())),2000,'result delivery timed out');
 if(process.connected)process.disconnect();
 process.exit(result.phase==='completed'?0:1);
}
function launch(plan,signal,emit,spawn=cp.fork){
 validatePlan(plan);if(signal.aborted)return Promise.resolve({phase:'aborted',failure:'owner cancelled'});
 const child=spawn(__filename,['--worker'],{execArgv:[],detached:false,env:{PATH:'/usr/bin:/bin:/basic/bin',LANG:'C',LD_LIBRARY_PATH:'/lib:/usr/local/lib:/basic/lib'},stdio:['ignore','pipe','pipe','ipc']});
 let result=null,bytes=0,closed=false,stopTimer=null,heartbeat=null;
 let timeout=()=>{};
 const cancel=()=>{if(!closed){if(child.connected)child.send({type:'cancel'},()=>{});if(!stopTimer)stopTimer=setTimeout(timeout,plan.stopTimeoutMs+2500);}};
 signal.addEventListener('abort',cancel,{once:true});
 return new Promise(resolve=>{
  const startupTimer=setTimeout(()=>timeout(),30000),deadline=plan.durationMs===0?null:setTimeout(()=>timeout(),plan.durationMs+45000);
  function finish(value){if(closed)return;closed=true;clearTimeout(startupTimer);clearTimeout(deadline);clearTimeout(stopTimer);clearTimeout(heartbeat);signal.removeEventListener('abort',cancel);resolve(value);}
  timeout=()=>{finish({phase:'recovery-blocked',failure:'guardian deadline exceeded; ownership not released'});if(child.connected)child.disconnect();child.stdout?.destroy();child.stderr?.destroy();child.unref();};
  for(const stream of [child.stdout,child.stderr])stream?.on('data',data=>{bytes+=data.length;if(bytes>65536)cancel();});
  child.on('message',message=>{
   if(closed)return;if(message?.type==='armed')clearTimeout(startupTimer);
   clearTimeout(heartbeat);heartbeat=setTimeout(()=>timeout(),message?.type==='result'?plan.stopTimeoutMs+2500:30000);
   if(message?.type==='result'){result=message.result;return;}
   Promise.resolve().then(()=>emit(message)).then(()=>{if(message?.type==='armed'&&child.connected&&!signal.aborted)child.send({type:'start'},()=>{});}).catch(cancel);
  });
  child.on('error',()=>{result={phase:'recovery-blocked',failure:'guardian could not start'};});
  child.on('close',(code,exitSignal)=>{if(!result||!['completed','aborted','recovery-blocked'].includes(result.phase)||exitSignal||(code!==0&&result.phase==='completed'))result={phase:'recovery-blocked',failure:'guardian exited without verified result'};finish(result);});
  child.send({type:'init',plan},error=>{if(error)cancel();});
 });
}
async function main(){
 const args=process.argv.slice(2);
 if(args.length===1&&args[0]==='--worker')return worker();
 if(args.length===2&&args[0]==='--check-plan'){readPlan(args[1]);console.log('Plan schema valid only; no live inspection performed.');return;}
 assert.ok(args.length===3&&args[0]==='--execute'&&args[2]==='--watching','Use --check-plan FILE (offline), or --execute FILE --watching (live; requires authorization)');
 assert.equal(process.getuid(),0,'root required');const s=fs.statSync(args[1]);assert.ok(s.uid===0&&!(s.mode&0o022),'unsafe plan owner/mode');
 const controller=new AbortController();for(const name of ['SIGTERM','SIGINT','SIGHUP'])process.on(name,()=>controller.abort());
 const result=await launch(readPlan(args[1]),controller.signal,message=>console.log(JSON.stringify(message)));
 console.log(JSON.stringify({type:'result',result}));process.exitCode=result.phase==='completed'?0:1;
}
if(require.main===module)main().catch(error=>{console.error(error.message);if(process.connected)process.disconnect();process.exitCode=1;});
module.exports={launch,readPlan};
