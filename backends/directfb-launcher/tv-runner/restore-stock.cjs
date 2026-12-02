'use strict';
// Bounded, idempotent cleanup. No power/reset commands and no competing GUI spawn.
const fs=require('fs'),cp=require('child_process'),crypto=require('crypto');
const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
function identity(pid,proc='/proc'){try{const s=fs.readFileSync(proc+'/'+pid+'/stat','utf8');return {pid:Number(pid),start:s.slice(s.lastIndexOf(')')+2).trim().split(/\s+/)[19],exe:fs.readlinkSync(proc+'/'+pid+'/exe')};}catch{return null;}}
function same(a,b){return a&&b&&a.pid===b.pid&&a.start===b.start&&a.exe===b.exe;}
function mounted(path){return fs.readFileSync('/proc/self/mountinfo','utf8').split('\n').some(x=>x.split(' ')[4]===path);}
async function restore(d){
 try{
  if(d.uiRoot&&(d.uiRoot!==d.pidFile.replace(/\/child\.json$/,'/ui')||d.uiPidFile!==d.pidFile.replace(/\/child\.json$/,'/ui-child.json')))throw Error('invalid UI cleanup scope');
  for(const pidFile of [d.pidFile,...(d.uiRoot?[d.uiPidFile]:[])]){
  let child=null;try{child=JSON.parse(fs.readFileSync(pidFile,'utf8'));}catch(e){if(e.code!=='ENOENT')throw e;}
  if(child&&same(identity(child.pid),child)){
   process.kill(child.pid,'SIGTERM');
   for(let i=0;i<40&&same(identity(child.pid),child);++i)await sleep(100);
   if(same(identity(child.pid),child))process.kill(child.pid,'SIGKILL');
   for(let i=0;i<20&&same(identity(child.pid),child);++i)await sleep(100);
   if(same(identity(child.pid),child))throw Error('replacement still alive');
  }
  }
  if(d.uiRoot){
   const mounts=fs.readFileSync('/proc/self/mountinfo','utf8').split('\n').map(x=>x.split(' ')[4]);
   if(mounts.some(p=>p===d.uiRoot||p?.startsWith(d.uiRoot+'/')))throw Error('foreign UI mount');
   try{const s=fs.lstatSync(d.uiRoot);if(!s.isDirectory()||s.uid!==0||(s.mode&0o022))throw Error('unowned UI stage');fs.rmSync(d.uiRoot,{recursive:true,force:true});}catch(e){if(e.code!=='ENOENT')throw e;}
  }
  if(mounted(d.target)){
   const a=fs.statSync(d.override),b=fs.statSync(d.target);
   if(a.dev!==b.dev||a.ino!==b.ino)throw Error('unowned launch override');
   try{cp.execFileSync('/bin/umount',[d.target],{timeout:5000,stdio:'pipe'});}catch(e){if(mounted(d.target))throw e;}
  }
  if(mounted(d.target)||crypto.createHash('sha256').update(fs.readFileSync(d.target)).digest('hex')!==d.originalHash)throw Error('original launch script not restored');
  let launched=false,launchError=null;
  for(let i=0;i<(d.restartClaim?300:200);++i){
   const gui=fs.readdirSync('/proc').filter(x=>/^\d+$/.test(x)).map(x=>identity(x)).filter(x=>x&&x.exe==='/opt/hisenseUI/bin/hisenseUI');
   if(gui.length>1)throw Error('multiple stock GUI processes');
   if(gui.length===1){
    const uids=fs.readFileSync('/proc/'+gui[0].pid+'/status','utf8').match(/^Uid:\s+(.+)$/m)[1].trim().split(/\s+/);
    if(uids.some(x=>x!=='311'))throw Error('unexpected stock GUI credentials');
    const unchanged=d.lower.every(x=>same(identity(x.pid),x));
    const sameBoot=fs.readFileSync('/proc/sys/kernel/random/boot_id','utf8').trim()===d.bootId;
    if(!unchanged||!sameBoot)throw Error('lower services or boot changed');
    return {ok:true,gui:gui[0],sameBoot,lowerUnchanged:unchanged,overrideRemoved:true,explicitStockLaunch:launched};
   }
   if(launchError)throw launchError;
   if(i===200&&d.restartClaim){
    if(crypto.createHash('sha256').update(fs.readFileSync('/usr/local/bin/secure_exec')).digest('hex')!==d.secureExecHash)throw Error('secure_exec pin changed');
    if(!d.lower.every(x=>same(identity(x.pid),x))||fs.readFileSync('/proc/sys/kernel/random/boot_id','utf8').trim()!==d.bootId)throw Error('baseline changed before stock launch');
    // One attempt shared with the independent watchdog; never steal a claim.
    try{fs.writeFileSync(d.restartClaim,'claimed\n',{flag:'wx',mode:0o600});launched=true;}catch(e){if(e.code!=='EEXIST')throw e;}
    if(launched){
     const child=cp.spawn('/usr/local/bin/secure_exec',['hisenseUI',d.target],{cwd:'/opt/hisenseUI',detached:true,stdio:'ignore'});
     child.on('error',e=>{launchError=e;});child.unref();
    }
   }
   await sleep(100);
  }
  return {ok:false,error:'launch override removed, but stock GUI restoration deadline expired; no reset attempted'};
 }catch(e){return {ok:false,error:e.message};}
}
// Removes stage directories left by finished earlier runs. Every doubt leaves the directory alone and says why.
// Entries are unlinked one by one (never recursive, never following links); the ui/ tree is therefore left alone.
const stageName=/^alvidaa-replacement-[A-Za-z0-9]{6}$/;
const stageEntries=['replacement','startgui.sh','restore.cjs','child.json','ui-child.json','watchdog.json','restart.claim','guard.ready','guard.lease','guard.lease.next'];
function sweepStale({emit,root='/dev/shm',proc='/proc',ownerUid=0}){
 for(const name of fs.readdirSync(root).filter(x=>stageName.test(x)).sort()){
  const path=root+'/'+name,receipt={stage:'stale-stage',path,removed:false};
  try{
   const dir=fs.lstatSync(path);
   if(!dir.isDirectory())throw Error('not a real directory');
   if(dir.uid!==ownerUid)throw Error('not owned by root');
   if(dir.mode&0o022)throw Error('writable by others');
   const entries=fs.readdirSync(path);receipt.entries=entries;
   const result=path+'/watchdog.json';
   try{const f=fs.lstatSync(result);if(f.isFile()&&f.size<=65536)receipt.watchdog=JSON.parse(fs.readFileSync(result,'utf8'));}catch(e){if(e.code!=='ENOENT')receipt.watchdog={unreadable:true};}
   for(const entry of entries){
    if(!stageEntries.includes(entry))throw Error('unexpected entry: '+entry);
    const f=fs.lstatSync(path+'/'+entry);
    if(!f.isFile()||f.uid!==ownerUid)throw Error('not a regular root-owned file: '+entry);
   }
   if(fs.readFileSync(proc+'/self/mountinfo','utf8').split('\n').some(x=>{const f=x.split(' ');return f[3]==='/'+name||f[3]?.startsWith('/'+name+'/')||f[4]===path||f[4]?.startsWith(path+'/');}))throw Error('mounted');
   const inside=link=>link===path||link.startsWith(path+'/');
   const gone=(read,arg)=>{try{return read(arg);}catch(e){if(e.code==='ENOENT'||e.code==='ESRCH')return null;throw e;}};
   for(const pid of fs.readdirSync(proc).filter(x=>/^\d+$/.test(x))){
    const base=proc+'/'+pid;
    const links=[gone(fs.readlinkSync,base+'/exe'),gone(fs.readlinkSync,base+'/cwd'),...(gone(fs.readdirSync,base+'/fd')||[]).map(fd=>gone(fs.readlinkSync,base+'/fd/'+fd))];
    if(links.some(x=>x&&inside(x))||gone(fs.readFileSync,base+'/cmdline')?.includes(path))throw Error('in use by process '+pid);
   }
   for(const pidFile of ['child.json','ui-child.json'])if(entries.includes(pidFile)){
    const child=JSON.parse(fs.readFileSync(path+'/'+pidFile,'utf8'));
    if(same(identity(child.pid,proc),child))throw Error('recorded process still running: '+pidFile);
   }
   if(entries.includes('guard.lease')||entries.includes('guard.lease.next')){
    const renewed=entries.includes('guard.lease')?fs.readFileSync(path+'/guard.lease','utf8').trim():'';
    const now=Math.floor(Number(fs.readFileSync(proc+'/uptime','utf8').split(' ')[0]));
    if(!/^\d+$/.test(renewed)||Number(renewed)>now||now-Number(renewed)<30)throw Error('guard lease not expired');
   }
   for(const entry of [...entries.filter(x=>x!=='watchdog.json'),...entries.filter(x=>x==='watchdog.json')])fs.unlinkSync(path+'/'+entry);
   fs.rmdirSync(path);receipt.removed=true;
  }catch(e){receipt.reason=e.message;}
  emit(receipt);
 }
}
restore.sweepStale=sweepStale;
restore.watchdogBudget=(cycles,ui=false)=>ui?210000:cycles===2?165000:65000;
module.exports=restore;
if(require.main===module){
 const immediate=process.argv[2]==='--restore-now',d=JSON.parse(process.argv[immediate?3:2]),started=Date.now();
 if(immediate){restore(d).then(result=>fs.writeFileSync(d.watchdogResult,JSON.stringify(result)));}
 else {const timer=setInterval(async()=>{
  if(same(identity(d.parent.pid),d.parent)&&Date.now()-started<restore.watchdogBudget(d.trialCycles,!!d.uiRoot))return;
  clearInterval(timer);const result=await restore(d);
  fs.writeFileSync(d.watchdogResult,JSON.stringify(result));
 },500);}
}
