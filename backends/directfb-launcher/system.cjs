'use strict';
const assert=require('node:assert/strict');const fs=require('node:fs');const crypto=require('node:crypto');const cp=require('node:child_process');const path=require('node:path');
const {startLoaderSession}=require('./loader_session.cjs');
const R=require('./runtime_resources.cjs');
const native=require('../../tools/directfb-research/tv-trial.cjs');
const {validatePlan}=require('./trial.cjs');
const MiB=1024*1024,hash=data=>crypto.createHash('sha256').update(data).digest('hex');
function text(file,limit){
 const fd=fs.openSync(file,'r'),data=Buffer.alloc(limit+1);let size=0;
 try{let n;while(size<data.length&&(n=fs.readSync(fd,data,size,data.length-size,null))>0)size+=n;assert.ok(size<=limit,'report exceeds bound');return data.subarray(0,size).toString('utf8');}finally{fs.closeSync(fd);}
}
function fingerprint(file,strict=true){
 const fd=fs.openSync(file,'r');
 try{
  const before=fs.fstatSync(fd);assert.ok(before.isFile()&&before.size<=128*MiB);
  if(strict){assert.equal(before.uid,0,'runtime asset not root-owned');assert.equal(before.mode&0o022,0,'writable runtime asset');}
  const digest=crypto.createHash('sha256'),block=Buffer.alloc(65536);let n,total=0;
  while((n=fs.readSync(fd,block,0,block.length,null))>0){total+=n;assert.ok(total<=before.size);digest.update(block.subarray(0,n));}
  const after=fs.fstatSync(fd);assert.equal(total,before.size);sameStat(before,after);
  return {stat:after,real:fs.realpathSync(file),sha256:digest.digest('hex')};
 }finally{fs.closeSync(fd);}
}
function sameStat(a,b){for(const key of ['dev','ino','mode','uid','gid','size','mtimeMs','ctimeMs'])assert.equal(b[key],a[key],'pinned file changed');}
function fusion(){
 const rows=text('/proc/fusion/0/fusionees',65536).trim().split('\n').filter(Boolean).map(line=>{const m=line.match(/^\(\s*(\d+)\)\s+0x[0-9a-f]+\s/);assert.ok(m,'unknown Fusion format');return m[1];}).sort();
 assert.ok(rows.length>0&&rows.length<=256&&new Set(rows).size===rows.length);return rows;
}
function mappedCode(report){
 const files=[];
 for(const line of report.split('\n').filter(Boolean)){
  const f=line.trim().split(/\s+/);assert.ok(f.length>=5&&/^[r-][w-][x-][ps]$/.test(f[1]),'invalid mapping');
  if(!f[1].includes('x'))continue;
  const name=f.slice(5).join(' ');
  if(['[vdso]','[vectors]','[sigpage]','[vsyscall]'].includes(name))continue;
  assert.ok(name.startsWith('/')&&!name.endsWith(' (deleted)'),'unowned executable mapping');files.push(name);
 }
 return [...new Set(files)];
}
function guardedRecord(record,allowed,readMaps=pid=>text('/proc/'+pid+'/maps',MiB)){
 return state=>{
  if(state.phase==='before-constructors'){
   const pid=Number(String(state.owner).split(':')[0]);assert.ok(Number.isInteger(pid)&&pid>1,'missing grant owner');
   for(const file of mappedCode(readMaps(pid)))assert.ok(allowed.has(file),'unapproved pre-grant mapping: '+file);
  }
  return record(state);
 };
}
function services(){
 const result={};
 for(const name of fs.readdirSync('/proc').filter(n=>/^\d+$/.test(n))){
  let comm;try{comm=text('/proc/'+name+'/comm',4096).trim();}catch{continue;}
  if(!['hisenseUI','systemserver','tvmain','app_man'].includes(comm))continue;
  assert.ok(!result[comm],'duplicate protected service');const p=R.parseStat(text('/proc/'+name+'/stat',65536),Number(name));
  const exe=fs.readlinkSync('/proc/'+name+'/exe');assert.ok(exe.startsWith('/')&&!exe.endsWith(' (deleted)'),'protected executable missing');
  assert.ok(R.sameLifetime(p,R.parseStat(text('/proc/'+name+'/stat',65536),Number(name))),'protected process raced');
  result[comm]={pid:p.pid,startTime:p.startTime,exe};
 }
 assert.equal(Object.keys(result).length,4,'protected service missing');return result;
}
function systemOps(plan){
 const hashes=validatePlan(plan),pins=new Map(),allowed=new Set(),directories=new Map();let runtime=null,runtimeStat=null,budget=null,ticksPerSecond=null;
 const now=()=>Number(process.hrtime.bigint()/1000000n);
 function pinParents(file){
  for(let dir=path.dirname(file);dir!=='/';dir=path.dirname(dir)){
   const s=fs.statSync(dir),real=fs.realpathSync(dir);
   if(dir==='/dev/shm'){
    assert.ok(s.isDirectory()&&s.uid===0&&(s.mode&0o1000)&&real===dir,'unsafe RAM staging root');
    assert.equal(fs.statfsSync(dir).type,0x01021994,'RAM staging is not tmpfs');
    assert.notEqual(s.dev,fs.statSync('/dev').dev,'RAM root is not a separate mount');
    directories.set(dir,{stat:s,real});break;
   }
   assert.ok(s.isDirectory()&&s.uid===0&&!(s.mode&0o022),'unsafe asset parent directory');
   directories.set(dir,{stat:s,real});
  }
 }
 function verifyPins(){
  for(const [file,pin] of pins){sameStat(pin.stat,fs.statSync(file));assert.equal(fs.realpathSync(file),pin.real,'asset target changed');}
  for(const [dir,pin] of directories){const s=fs.statSync(dir);for(const key of ['dev','ino','mode','uid','gid'])assert.equal(s[key],pin.stat[key],'asset directory changed');assert.equal(fs.realpathSync(dir),pin.real);}
 }
 function preferences(){let c;try{c=JSON.parse(text('/APPS/free-my-tv/context.json',MiB));}catch{throw Error('invalid preference context');}assert.equal(typeof c.prefs,'string');assert.equal(hash(c.prefs),plan.expected.preferences,'preferences changed');}
 function reserves(){for(const [dir,floor] of [['/APPS',65*MiB],['/var/local',32*MiB]]){const s=fs.statfsSync(dir);assert.ok(s.bavail*s.bsize>=floor,'persistent reserve breached');}}
 const ops={
  now,wait:ms=>new Promise(resolve=>setTimeout(resolve,ms)),
  prepare(){
   assert.equal(process.getuid(),0,'root required');assert.equal(process.execPath,plan.phoenix,'guardian executable differs');
   for(const [file,expected] of hashes){const pin=fingerprint(file);assert.equal(pin.sha256,expected,'runtime hash differs');pins.set(file,pin);allowed.add(pin.real);pinParents(file);pinParents(pin.real);}
   // The running controller and all local helpers must also be pinned.
   for(const file of Object.keys(require.cache)){if(file.startsWith(__dirname+'/')||file.includes('/tools/directfb-research/')||file.includes('/tools/launcher-host/'))assert.ok(hashes.has(file),'unlisted controller module: '+file);}
   for(const [key,file] of Object.entries(native.FILES)){const pin=fingerprint(file,false);assert.equal(pin.sha256,plan.expected[key],'native baseline changed');pins.set(file,pin);}
   for(const dir of plan.libDirs){const s=fs.statSync(dir);assert.ok(s.isDirectory()&&s.uid===0&&!(s.mode&0o022),'unsafe library directory');}
   preferences();reserves();
   ticksPerSecond=Number(cp.execFileSync(plan.launcher,['--clock-ticks'],{env:{PATH:'/usr/bin:/bin:/basic/bin',LD_LIBRARY_PATH:plan.libDirs.join(':')},timeout:3000,maxBuffer:1024}).toString().trim());
   assert.ok(Number.isSafeInteger(ticksPerSecond)&&ticksPerSecond>0&&ticksPerSecond<=100000,'invalid clock tick frequency');
   budget=R.armBudget(R.memorySnapshot(fs,'interactive'),'interactive');
   runtime=fs.mkdtempSync('/dev/shm/alvidaa-directfb-runtime-');fs.chmodSync(runtime,0o700);runtimeStat=fs.statSync(runtime);
  },
  acquire:()=>native.makeJournal(),
  baseline:()=>{const current=services();for(const service of Object.values(current)){const pin=fingerprint(service.exe,false);if(pins.has(service.exe)){const old=pins.get(service.exe);sameStat(old.stat,pin.stat);assert.equal(old.sha256,pin.sha256,'protected executable changed during preparation');}else pins.set(service.exe,pin);}assert.deepEqual(services(),current,'protected process raced');return {services:current,fusion:fusion()};},
  verify(baseline){verifyPins();preferences();reserves();assert.deepEqual(services(),baseline.services,'protected service lifetime changed');},
  verifyRestored(baseline){verifyPins();preferences();assert.deepEqual(services(),baseline.services);assert.deepEqual(fusion(),baseline.fusion,'native Fusion membership not restored');for(const [file,pin] of pins)assert.equal(fingerprint(file,false).sha256,pin.sha256,'final hash differs');},
  start({signal,arm,record}){return startLoaderSession({file:plan.program,args:['--duration-ms',String(plan.durationMs)],
   launcherFile:plan.launcher,launcherHash:hashes.get(plan.launcher),executableHash:hashes.get(plan.program),
   env:{PATH:'/usr/bin:/bin:/basic/bin',HOME:runtime,LANG:'C',LD_LIBRARY_PATH:plan.libDirs.join(':')},
   interactiveSession:true,applicationPipe:true,durationMs:plan.durationMs===0?0:plan.durationMs+30000,signal,arm,record:guardedRecord(record,allowed),
   // Mapping policy must not prevent signalling our still identity-verified child.
   inspect:pid=>R.inspectExecutable(pid,process.pid)});},
  async sample(session){
   let child;try{child=R.sampleProcess(session.child.pid,process.pid);}catch(error){await new Promise(resolve=>setImmediate(resolve));if(!session.state().alive)return null;throw error;}
   const owned=R.inspectExecutable(session.child.pid,process.pid);
   assert.ok(owned&&owned.startTime===child.startTime&&[hashes.get(plan.program),hashes.get(plan.launcher)].includes(owned.sha256),'child executable ownership changed');
   for(const file of mappedCode(text('/proc/'+child.pid+'/maps',MiB)))assert.ok(allowed.has(file),'unapproved code mapping: '+file);
   const cpu=process.cpuUsage();
   return {at:now(),ticksPerSecond,child,memory:R.memorySnapshot(fs,'interactive'),guardian:{rss:process.memoryUsage().rss,userUs:cpu.user,systemUs:cpu.system}};
  },
  validateSample(first,last,current){
   R.checkBudget(budget,current.memory,current.child,first.child,ticksPerSecond);
   if(last){assert.ok(current.at>=last.at,'sample clock regressed');assert.ok(current.child.cpuTicks>=last.child.cpuTicks,'CPU counter regressed');assert.ok(current.memory.stallUs>=last.memory.stallUs,'memory stall counter regressed');}
  },
  cleanup(){if(runtime){const s=fs.lstatSync(runtime);assert.ok(s.isDirectory()&&!s.isSymbolicLink()&&s.ino===runtimeStat.ino&&s.dev===runtimeStat.dev&&s.uid===0);fs.rmdirSync(runtime);runtime=null;}}
 };
 return ops;
}
module.exports={systemOps,mappedCode,sameStat,fingerprint,guardedRecord};
