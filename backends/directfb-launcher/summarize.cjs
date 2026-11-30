#!/usr/bin/env node
'use strict';
const assert=require('node:assert/strict');const fs=require('node:fs');
function summarize(text){
 assert.ok(Buffer.byteLength(text)<=16*1024*1024,'telemetry too large');
 let result=null,first=null,last=null,count=0,peakRss=0,minAvailable=Infinity,peakGuardianRss=0;
 for(const line of text.split('\n').filter(Boolean)){
  assert.ok(line.length<=65536,'record too large');let row;try{row=JSON.parse(line);}catch{throw Error('invalid telemetry JSON');}
  assert.ok(!result,'records after final result');
  assert.ok(['armed','visible','sample','result'].includes(row?.type),'unknown telemetry record');
  if(row.type==='result'){result=row.result;continue;}
  if(row.type!=='sample')continue;
  const s=row.sample;assert.ok(s?.child&&s.memory);
  for(const value of [s.at,s.ticksPerSecond,s.child.rss,s.child.cpuTicks,s.memory.available])assert.ok(Number.isSafeInteger(value)&&value>=0,'invalid telemetry counter');
  assert.ok(s.ticksPerSecond>0);
  if(last){assert.ok(s.at>=last.at&&s.child.cpuTicks>=last.child.cpuTicks,'regressed telemetry');assert.equal(s.ticksPerSecond,last.ticksPerSecond);assert.equal(s.child.pid,last.child.pid);assert.equal(s.child.startTime,last.child.startTime);}
  if(s.guardian){for(const v of Object.values(s.guardian))assert.ok(Number.isSafeInteger(v)&&v>=0);peakGuardianRss=Math.max(peakGuardianRss,s.guardian.rss);}
  first ||= s;last=s;count++;peakRss=Math.max(peakRss,s.child.rss);minAvailable=Math.min(minAvailable,s.memory.available);
 }
 assert.ok(result,'missing final result; transport exit is not acceptance');
 const successful=result.phase==='completed'&&!result.failure&&!result.recoveryFailure&&result.status?.closed===true&&result.status.frames>0&&result.status.done?.result===0&&result.status.done.cleanup===true;
 return {accepted:successful,phase:result.phase,samples:count,peakApplicationRss:count?peakRss:null,
  peakGuardianRss:peakGuardianRss||null,minSystemAvailable:count?minAvailable:null,
  sampledCpuSeconds:count?(last.child.cpuTicks-first.child.cpuTicks)/first.ticksPerSecond:null,
  firstFrameObservedMs:result.status?.firstFrameAt!=null&&Number.isSafeInteger(result.started)?result.status.firstFrameAt-result.started:null,
  frames:result.status?.frames??0,failure:result.failure||result.recoveryFailure||null,
  limitation:'API/ownership receipts and RSS counters are not physical-display, latency, video-decoding or total GPU-memory proof'};
}
if(require.main===module){try{assert.equal(process.argv.length,3,'summarize.cjs EVENTS.jsonl');assert.ok(fs.statSync(process.argv[2]).size<=16*1024*1024);const result=summarize(fs.readFileSync(process.argv[2],'utf8'));console.log(JSON.stringify(result,null,2));if(!result.accepted)process.exitCode=1;}catch(error){console.error(error.message);process.exitCode=1;}}
module.exports={summarize};
