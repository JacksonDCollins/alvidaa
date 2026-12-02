'use strict';
// Single short trial. Recovery stops our process and unmounts our override; never reboots.
const fs=require('fs'),cp=require('child_process'),crypto=require('crypto');
const data=__DATA__;
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
const hash=p=>{const fd=fs.openSync(p,'r'),h=crypto.createHash('sha256'),buffer=Buffer.alloc(65536);try{let n;while((n=fs.readSync(fd,buffer,0,buffer.length,null)))h.update(buffer.subarray(0,n));return h.digest('hex');}finally{fs.closeSync(fd);}};
const emit=x=>{console.log(JSON.stringify(x));};
// UI-only pre-takeover reserve: >3x measured recovery-loader RSS (19,404 KiB).
// Once stock exits, retain the original 192 MiB floor plus staging budgets.
const preTakeoverKiB=data.fmtv?65536:196608;
function admitMemory(phase,minimumKiB){const availableKiB=Number(fs.readFileSync('/proc/meminfo','utf8').match(/^MemAvailable:\s+(\d+)/m)?.[1]||0);emit({stage:'memory',phase,availableKiB,minimumKiB,rssKiB:Math.ceil(process.memoryUsage().rss/1024),peakKiB:process.resourceUsage().maxRSS});if(availableKiB<minimumKiB)throw Error('memory floor at '+phase);}
function identity(pid){try{const base='/proc/'+pid,s=fs.readFileSync(base+'/stat','utf8'),status=fs.readFileSync(base+'/status','utf8');return {pid:Number(pid),exe:fs.readlinkSync(base+'/exe'),start:s.slice(s.lastIndexOf(')')+2).trim().split(/\s+/)[19],uids:status.match(/^Uid:\s+(.+)$/m)[1].trim().split(/\s+/).map(Number)};}catch(e){return null;}}
function same(a,b){return !!a&&!!b&&a.pid===b.pid&&a.start===b.start&&a.exe===b.exe;}
const originals=['/usr/local/bin/systemserver','/usr/local/bin/tvmain','/opt/hisenseUI/bin/hisenseUI','/basic/app_man'];
function baseline(){return fs.readdirSync('/proc').filter(x=>/^\d+$/.test(x)).map(identity).filter(x=>x&&originals.includes(x.exe)).sort((a,b)=>a.pid-b.pid);}
function ownedKill(id,signal){if(same(identity(id.pid),id))process.kill(id.pid,signal);}
(async()=>{
 if(data.plexTrial&&(!data.fmtv||!data.nativeAlvidaa||!data.nativePlex||!data.nativeExit||data.interactive||data.statusOnly||data.navigationOnly||data.settingsTrial||data.sourceTrial||data.nativeCycles===2))throw Error('invalid Plex trial mode');
 // App trial: the same finite trial aimed at one catalog browser app (42 is Plex).
 if(data.trialApp!==undefined&&data.trialApp!==null&&(data.plexTrial!==true||typeof data.trialApp!=='string'||!/^[1-9][0-9]{0,15}$/.test(data.trialApp)))throw Error('invalid app trial mode');
 if(data.navigationOnly&&(!data.fmtv||!data.nativeAlvidaa||!data.nativePlex||data.interactive||data.statusOnly||data.nativeExit||data.settingsTrial||data.sourceTrial))throw Error('invalid navigation-only mode');
 if(data.settingsTrial&&(!data.fmtv||!data.nativeAlvidaa||!data.nativePlex||data.interactive||data.statusOnly||data.nativeExit||data.navigationOnly||data.plexTrial||data.sourceTrial||typeof data.settingsTrialSource!=='string'))throw Error('invalid settings trial mode');
 if(data.sourceTrial&&(!data.fmtv||!data.nativeAlvidaa||!data.nativePlex||data.interactive||data.statusOnly||data.nativeExit||data.navigationOnly||data.plexTrial||data.settingsTrial||typeof data.sourceTrialSource!=='string'||(data.sourceInput!==null&&data.sourceInput!==undefined&&!/^(TV|AVS|HDMI[1-3])$/.test(data.sourceInput))))throw Error('invalid source trial mode');
 // Journey: source, app, source, app in one native process on the normal production UI and session.
 if(data.journeyTrial&&(!data.fmtv||!data.nativeAlvidaa||!data.nativePlex||!data.nativeExit||data.interactive||data.statusOnly||data.navigationOnly||data.plexTrial||data.settingsTrial||data.sourceTrial||data.nativeCycles===2||typeof data.journeyTrialSource!=='string'))throw Error('invalid journey trial mode');
 const before=baseline(),gui=before.find(x=>x.exe===originals[2]);
 if(before.length!==4||new Set(before.map(x=>x.exe)).size!==4||!gui||gui.uids.some(x=>x!==311))throw Error('unexpected baseline');
 for(const [lib,m] of Object.entries(data.manifest))if(lib!=='executable'&&hash('/usr/local/lib/'+lib)!==m.sha256)throw Error('library changed: '+lib);
 for(const pin of data.graphicsPins)if(hash(pin.path)!==pin.sha256)throw Error('graphics library changed: '+pin.path);
 const originalPath='/opt/hisenseUI/startgui.sh',originalHash=hash(originalPath);
 if(fs.readFileSync('/proc/self/mountinfo','utf8').split('\n').some(x=>x.split(' ')[4]===originalPath))throw Error('existing startgui override');
 const parent=fs.statSync('/dev/shm');if(fs.realpathSync('/dev/shm')!=='/dev/shm'||parent.uid!==0||(parent.mode&0o1777)!==0o1777)throw Error('unsafe staging parent');
 let NativeService=null,checkPlexProfile=null,checkBrowserFirmware=null,appMessages=null,browserApps=null;
 if(data.nativePlex){
  const load=(source,dependencies={})=>{const m={exports:{}};const scopedRequire=name=>{if(Object.hasOwn(dependencies,name))return dependencies[name];if(name.startsWith('.'))throw Error('missing embedded dependency');return require(name);};new Function('require','module',source)(scopedRequire,m);return m.exports;};
  const profiles=data.nativeAppProfile?load(data.nativeAppProfile):null;
  NativeService=load(data.nativeService,profiles?{'./native_app_profile.cjs':profiles}:{}).NativeService;appMessages=load(data.appMessages);
  const plexProfile=load(data.plexProfile);checkPlexProfile=plexProfile.checkPlexProfile;checkBrowserFirmware=plexProfile.checkBrowserFirmware;
  // Catalog browser apps at the stock bar: AllAppsData fields + config read at launch.
  browserApps=profiles?.createBrowserApps?profiles.createBrowserApps():null;
  if(!checkPlexProfile())throw Error('unsupported Plex profile');
 }
 admitMemory('prepare',preTakeoverKiB);
 for(const [p,reserve] of [['/APPS',65*1024*1024],['/var/local',32*1024*1024]]){const s=fs.statfsSync(p);if(s.bavail*s.bsize<reserve)throw Error('disk reserve at '+p);}
 try{const m={exports:{}};new Function('require','module',data.restoreScript)(require,m);m.exports.sweepStale({emit});}catch(e){emit({stage:'stale-stage-error',message:e.message});}
 const stage=fs.mkdtempSync('/dev/shm/alvidaa-replacement-');fs.chmodSync(stage,0o711);
 // Held open until exit so a later run's sweep sees this stage as in use.
 fs.openSync(stage,fs.constants.O_RDONLY|fs.constants.O_DIRECTORY);
 const file=stage+'/replacement',override=stage+'/startgui.sh',uiRoot=stage+'/ui';
 if(!data.fmtv)fs.writeFileSync(file,Buffer.from(data.binary,'base64'),{flag:'wx',mode:0o555});
 fs.writeFileSync(override,'#!/bin/sh\n# Temporary trial: original executable is untouched.\nexit 0\n',{flag:'wx',mode:0o555});
 if(!data.fmtv&&hash(file)!==data.manifest.executable.sha256)throw Error('payload mismatch');
 if(data.fmtv){
  // Stage and pin the UI package while stock is running and untouched. The cleanup guard is armed only
  // afterwards, so its clock starts at takeover; a failure here removes only this fresh stage.
  const stagingStart=Date.now(),packageBytes=data.uiFiles.reduce((n,f)=>n+f.bytes,0);
  try{
   if(global.__fmtvHostGone())throw Error('host disconnected before staging');
   admitMemory('before-staging',65536+Math.ceil(packageBytes/1024));
   const space=fs.statfsSync(stage);if(space.bavail*space.bsize<packageBytes+8*1024*1024)throw Error('RAM filesystem reserve');
   await global.__fmtvUpload(uiRoot,data.uiFiles,180000);
   fs.renameSync(uiRoot+'/assets/native-replacement',file);fs.chmodSync(file,0o555);
   if(hash(file)!==data.manifest.executable.sha256)throw Error('UI executable pin');
   emit({stage:'ui-staged',bytes:packageBytes,files:data.uiFiles.length,ms:Date.now()-stagingStart});
  }catch(e){
   try{fs.rmSync(stage,{recursive:true,force:true});emit({stage:'stage-removed'});}catch(cleanup){emit({stage:'stage-cleanup-failed',message:cleanup.message});}
   throw e;
  }
 }
 const env={PATH:'/usr/local/bin:/usr/sbin:/usr/bin:/basic/bin:/sbin:/bin',LD_LIBRARY_PATH:'/lib:/usr/local/lib:/basic/lib:/vendor/lib/directfb:/mslib:/vendor/lib',DB_HOME:'/var/tvservice'};
 const bootId=fs.readFileSync('/proc/sys/kernel/random/boot_id','utf8').trim();
 const recoveryFile=stage+'/restore.cjs';fs.writeFileSync(recoveryFile,data.restoreScript,{flag:'wx',mode:0o500});
 const recovery={trialCycles:data.nativeCycles===2?2:1,target:originalPath,override,originalHash,bootId,lower:before.filter(x=>x.exe!==originals[2]),parent:identity(process.pid),pidFile:stage+'/child.json',watchdogResult:stage+'/watchdog.json',restartClaim:stage+'/restart.claim',secureExecHash:'56d583ec6362d1c601d9da91d684fd30ca492c229d3e710fb36931506e63d06f'};
 if(data.fmtv){recovery.uiRoot=uiRoot;recovery.uiPidFile=stage+'/ui-child.json';}
 const lease=data.interactive?stage+'/guard.lease':'';
 const renewLease=()=>{fs.writeFileSync(lease+'.next',Math.floor(Number(fs.readFileSync('/proc/uptime','utf8').split(' ')[0]))+'\n',{flag:'wx',mode:0o600});fs.renameSync(lease+'.next',lease);};
 if(lease)renewLease();
 const restore=require(recoveryFile);
 const phoenix='/opt/pkgs/tv.vidaa.app.phoenix/bin/phoenix',busybox='/usr/local/bin/busybox';
 if(data.fmtv&&hash(busybox)!==data.busyboxHash)throw Error('guard executable changed');
 const guard=cp.spawn(data.fmtv?busybox:phoenix,data.fmtv?['sh','-c',data.guardScript,'fmtv-guard',busybox,String(process.pid),recovery.parent.start,recovery.parent.exe,phoenix,recoveryFile,JSON.stringify(recovery),stage+'/guard.ready',lease]:[recoveryFile,JSON.stringify(recovery)],{env,detached:true,stdio:'ignore'});guard.unref();
 await sleep(150);const guardId=identity(guard.pid);if(!guardId||guardId.uids.some(x=>x!==0)||(data.fmtv&&(guardId.exe!==busybox||fs.readFileSync(stage+'/guard.ready','utf8')!=='READY\n')))throw Error('cleanup guard absent');
 const guardOwned=()=>{const current=identity(guardId.pid);return same(current,guardId)||(data.fmtv&&current?.pid===guardId.pid&&current.start===guardId.start&&current.exe===phoenix&&current.uids.every(x=>x===0));};
 emit({stage:'watchdog-armed',guard:guardId,bootId,originalHash,before,temporaryStage:stage});
 let child=null,childId=null,ui=null,artwork=null,catalogArtwork=null,nativeDrawing=false,artworkStopped=false,closed=false,out=[],err=[],receipts=[],limit=0,heart=null,leaseTimer=null,catalogTimer=null,rateAt=Date.now(),rasterPending='',rasterSummary='',rasterSplit='',rasterLines=[];
 function consume(x){if(data.interactive&&Date.now()-rateAt>=1000){limit=0;rateAt=Date.now();}limit+=x.length;if(limit>256*1024){ownedKill(childId,'SIGKILL');return false;}return true;}
 try{
  if(lease)leaseTimer=setInterval(()=>{if(!global.__fmtvHostGone()||global.__fmtvStopRequested())renewLease();},1000);
  if(data.fmtv&&global.__fmtvHostGone())throw Error('host disconnected before takeover');
  admitMemory('before-takeover',preTakeoverKiB);
  cp.execFileSync('mount',['--bind',override,originalPath],{env,timeout:5000});
  const a=fs.statSync(override),b=fs.statSync(originalPath);
  if(a.dev!==b.dev||a.ino!==b.ino)throw Error('override not mounted');
  if(!same(identity(gui.pid),gui))throw Error('stock identity changed before stop');
  ownedKill(gui,'SIGTERM');for(let i=0;i<30&&same(identity(gui.pid),gui);++i)await sleep(100);
  if(same(identity(gui.pid),gui))ownedKill(gui,'SIGKILL');
  for(let i=0;i<20&&same(identity(gui.pid),gui);++i)await sleep(100);
  if(baseline().some(x=>x.exe===originals[2]))throw Error('stock owner remains');
  emit({stage:'stock-owner-stopped'});
  if(data.fmtv){
   const needed=196608+65536+Math.ceil(data.uiFiles.reduce((n,f)=>n+f.bytes,0)/1024);
   admitMemory('after-stock-stop',needed);
   const state=recovery.uiRoot+'/state';fs.mkdirSync(state,{mode:0o700});fs.chownSync(state,311,311);
   if(data.nativeAlvidaa){
    // Metadata only. Authority remains in the native session/profile gate.
    let catalog=Buffer.from(JSON.stringify({apps:[{id:'42',name:'Plex'}],inputs:[]}));
    const catalogFile=recovery.uiRoot+'/assets/catalog.json';
    if(fs.existsSync(catalogFile)){
     const fd=fs.openSync(catalogFile,fs.constants.O_RDONLY|fs.constants.O_NOFOLLOW|fs.constants.O_NONBLOCK);
     try{const st=fs.fstatSync(fd);if(!st.isFile()||st.uid!==0||st.nlink!==1||st.size<=0||st.size>131072)throw Error('invalid packaged catalog');catalog=fs.readFileSync(fd);if(catalog.length!==st.size)throw Error('catalog changed');}finally{fs.closeSync(fd);}
    }
    const catalogFd=fs.openSync(state+'/catalog.json',fs.constants.O_WRONLY|fs.constants.O_CREAT|fs.constants.O_EXCL|fs.constants.O_NOFOLLOW,0o444);
    try{fs.writeFileSync(catalogFd,catalog);fs.fchmodSync(catalogFd,0o444);}finally{fs.closeSync(catalogFd);}
    if(data.nativeCatalog){
     const module={exports:{}};new Function('require','module',data.nativeCatalog)(require,module);
     let art=null;
     const artworkAdmit=()=>{
      if(!nativeDrawing||artworkStopped||closed||!childId)return false;
      const current=identity(childId.pid);
      return same(current,childId)&&current.uids?.length===4&&current.uids.every(uid=>uid===311)&&Number(fs.readFileSync('/proc/meminfo','utf8').match(/^MemAvailable:\s+(\d+)/m)?.[1]||0)>=262144;
     };
     if(data.nativeArtwork){
      const imageModule={exports:{}};new Function('require','module',data.nativeArtwork)(require,imageModule);art=imageModule.exports;
      const decoder=data.uiFiles.find(x=>x.name==='assets/image-asset');
      try{if(!decoder)throw Error('native artwork decoder absent');artwork=new art.NativeArtwork({directory:state,decode:art.createDecoder(recovery.uiRoot+'/assets/image-asset',{sha256:decoder.sha256,admit:artworkAdmit})});}
      catch{emit({stage:'native-artwork',available:false});}
     }
     const publisher=new module.exports.NativeCatalog(state,JSON.parse(catalog.toString()),{planArtwork:art?.planArtwork,launchable:browserApps?documents=>browserApps.launchable(documents.cloud):null});
     catalogArtwork=new module.exports.NativeCatalogArtwork(publisher,artwork,{admit:artworkAdmit});
     let available=publisher.refresh();emit({stage:'native-catalog',available});
     catalogTimer=setInterval(()=>{
      catalogArtwork.tick().then(next=>{
       if(artworkStopped)return;
       if(next!==available){available=next;emit({stage:'native-catalog',available});}
      }).catch(()=>emit({stage:'native-artwork',available:false}));
     },2000);
    }
    emit({stage:'ui-ready',ui:'native-alvidaa',worker:null});
   }else{
    throw Error('Unsupported UI variant: only native-alvidaa is supported');
   }
   admitMemory('before-renderer',196608);
  }
  let profileFd=null,assetsFd=null,sceneFd=null;
  try{
   if(data.nativePlex){
    profileFd=fs.openSync('/opt/webengine/configs/42_config.json',fs.constants.O_RDONLY|fs.constants.O_NOFOLLOW);
    if(hash('/proc/self/fd/'+profileFd)!=='b8eaf4c0b434efd188f35fec8ab9c743b6a3c2f9ea9bc7a45901e0e41452b085')throw Error('opened profile changed');
   }
   if(data.fmtv){assetsFd=fs.openSync(recovery.uiRoot+'/assets',fs.constants.O_RDONLY|fs.constants.O_DIRECTORY|fs.constants.O_NOFOLLOW);sceneFd=fs.openSync(recovery.uiRoot+'/state',fs.constants.O_RDONLY|fs.constants.O_DIRECTORY|fs.constants.O_NOFOLLOW);}
   child=cp.spawn(file,[data.plexTrial?(data.trialApp&&data.trialApp!=='42'?'--replacement-fmtv-app-trial='+data.trialApp:'--replacement-fmtv-plex-trial'):data.journeyTrial?'--replacement-fmtv-journey-trial':data.sourceTrial?'--replacement-fmtv-source-trial':data.settingsTrial?'--replacement-fmtv-settings-trial':data.navigationOnly?'--replacement-fmtv-navigation':data.fmtv?'--replacement-fmtv-session':data.nativePlex?'--replacement-firmware-session':'--replacement-trial'],{env:{...env,...(Number.isInteger(data.gpuSwapInterval)&&data.gpuSwapInterval>=0&&data.gpuSwapInterval<=9?{ALVIDAA_GPU_SWAP_INTERVAL:String(data.gpuSwapInterval)}:{}),...(data.gpuFinish?{ALVIDAA_GPU_FINISH:'1'}:{})},stdio:data.nativePlex?['ignore','pipe','pipe','pipe','pipe','ignore','pipe',profileFd,'pipe',...(data.fmtv?[assetsFd,sceneFd]:[])]:['ignore','pipe','pipe','pipe','pipe']});
  }finally{for(const fd of [profileFd,assetsFd,sceneFd])if(fd!==null)fs.closeSync(fd);} 
  // Bounded early capture so an immediate child exit is diagnosable; later listeners are unchanged.
  const early={code:null,signal:null,error:null,stdout:Buffer.alloc(0),stderr:Buffer.alloc(0)},earlyClosed=new Promise(resolve=>child.once('close',(code,signal)=>{early.code=code;early.signal=signal;resolve();}));
  const earlyCollect=name=>x=>{early[name]=Buffer.concat([early[name],x]).subarray(0,2048);};
  child.once('error',e=>{early.error=e.message;});child.stdout.on('data',earlyCollect('stdout'));child.stderr.on('data',earlyCollect('stderr'));
  childId=identity(child.pid);
  if(!childId){await Promise.race([earlyClosed,sleep(1000)]);throw Error('replacement absent: code='+early.code+' signal='+early.signal+(early.error?' error='+early.error:'')+' stderr='+JSON.stringify(early.stderr.toString())+' stdout='+JSON.stringify(early.stdout.toString()));}
  const spawnId={...childId};
  childId.exe=file; // exec may still be in progress; signalling rechecks the final path.
  fs.writeFileSync(recovery.pidFile,JSON.stringify(childId),{flag:'wx',mode:0o600});
  let firstFrame=0,ready=false,registered=false,pending='',nativeSince=0,exitInjected=false,resumedGeneration=0;
  const trialApp=data.trialApp||'42';
  // Plex keeps its pinned profile; catalog apps need only the pinned stock sources.
  const appQualified=route=>route==='42'?checkPlexProfile():checkBrowserFirmware();
  const cycles=data.nativeCycles===2?2:1;let cycle=1;
  const broker=data.nativePlex?new NativeService(line=>child.stdio[6].write(line),{messages:appMessages,browserApps,unanswered:row=>emit({stage:'app-message-unanswered',...row}),receipt:row=>emit(row),allowExit:data.nativeExit===true,qualify:route=>!data.navigationOnly&&!data.settingsTrial&&!data.sourceTrial&&ready&&registered&&!!firstFrame&&Number(fs.readFileSync('/proc/meminfo','utf8').match(/^MemAvailable:\s+(\d+)/m)?.[1]||0)>=196608&&!baseline().some(x=>x.exe===originals[2])&&same(identity(child.pid),childId)&&appQualified(route)}):null;
  if(broker){
   let privatePending='';child.stdio[6].on('error',()=>broker.fail());
   child.stdio[8].on('error',()=>broker.fail());
   child.stdio[8].on('data',x=>{
    if(!consume(x))return;
    emit({stage:'private-apm',hex:x.toString('hex')});privatePending+=x.toString();
    try{let end;while((end=privatePending.indexOf('\n'))>=0){if(end>4096)throw Error('private frame too large');const row=JSON.parse(privatePending.slice(0,end));privatePending=privatePending.slice(end+1);broker.appEvent(row);}if(privatePending.length>4096)throw Error('private frame too large');}catch{broker.fail();}
   });
  }
  let plexTrial=null,plexFailure=null,plexComplete=false,plexStarted=false,plexFinishing=false,plexReleased=false,plexUnregistered=false,plexExited=false;
  const plexOwned=()=>ready&&registered&&!!firstFrame&&!closed&&same(identity(child.pid),childId)&&!baseline().some(x=>x.exe===originals[2]);
  if(data.plexTrial){
   const module={exports:{}};new Function('module',data.plexTrialSource)(module);
   plexTrial=new module.exports.PlexTrial(line=>{
    if(!plexOwned()||!nativeDrawing||!child.stdio[6].writable)throw Error('Plex control owner absent');
    child.stdio[6].write(line);
   },emit,Date.now(),{broker,appId:trialApp,admit:()=>{
    if(!plexOwned()||!appQualified(trialApp))throw Error('Plex owner/profile absent');
    admitMemory('plex-trial-control-or-return',196608);
   }});
  }
  let settings=null,settingsFailure=null,settingsComplete=false,settingsUnregistered=false,settingsExited=false,settingsCloseRefused=false;
  const settingsOwned=()=>ready&&registered&&!!firstFrame&&!closed&&nativeDrawing&&same(identity(child.pid),childId)&&!baseline().some(x=>x.exe===originals[2]);
  if(data.settingsTrial){
   const module={exports:{}};new Function('module',data.settingsTrialSource)(module);
   settings=new module.exports.SettingsTrial(line=>{
    if(!settingsOwned()||!child.stdio[6].writable)throw Error('settings control owner absent');
    child.stdio[6].write(line);
   },emit,Date.now(),{expect:data.settingsExpect??null,target:data.settingsTarget??null,admit:()=>{
    if(!settingsOwned())throw Error('settings owner absent');
    admitMemory('settings-trial-control',196608);
   }});
  }
  let source=null,sourceFailure=null,sourceComplete=false,sourceReleased=false,sourceUnregistered=false,sourceExited=false;
  const sourceAlive=()=>ready&&registered&&!!firstFrame&&!closed&&same(identity(child.pid),childId)&&!baseline().some(x=>x.exe===originals[2]);
  if(data.sourceTrial){
   const module={exports:{}};new Function('module',data.sourceTrialSource)(module);
   source=new module.exports.SourceTrial(line=>{
    if(!sourceAlive()||!nativeDrawing||!child.stdio[6].writable)throw Error('source control owner absent');
    child.stdio[6].write(line);
   },emit,Date.now(),{input:data.sourceInput??null,admit:()=>{
    if(!sourceAlive())throw Error('source owner absent');
    admitMemory('source-trial-control',196608);
   }});
  }
  let journey=null,journeyFailure=null,journeyComplete=false,journeyReleased=false,journeyUnregistered=false,journeyExited=false;
  if(data.journeyTrial){
   const module={exports:{}};new Function('module',data.journeyTrialSource)(module);
   journey=new module.exports.JourneyTrial(line=>{
    if(!sourceAlive()||!nativeDrawing||!child.stdio[6].writable)throw Error('journey control owner absent');
    child.stdio[6].write(line);
   },emit,Date.now(),{broker,admit:()=>{
    if(!sourceAlive())throw Error('journey owner absent');
    admitMemory('journey-trial-control-or-exit',196608);
   }});
  }
  let navigation=null,navigationFailure=null,navigationComplete=false;
  const navigationOwned=()=>ready&&registered&&!!firstFrame&&!closed&&nativeDrawing&&same(identity(child.pid),childId)&&!baseline().some(x=>x.exe===originals[2]);
  if(data.navigationOnly){
   const module={exports:{}};new Function('module',data.navigationTrial)(module);
   navigation=new module.exports.NavigationTrial(line=>{
    if(!ready||!registered||!firstFrame||closed||!nativeDrawing||!same(identity(child.pid),childId)||!child.stdio[6].writable)throw Error('navigation control owner absent');
    child.stdio[6].write(line);
   },emit,Date.now(),{id:crypto.randomBytes(16).toString('hex'),admit:()=>{
    if(!navigationOwned())throw Error('navigation owner absent');
    admitMemory('navigation-control-or-capture',196608);
   }});
   global.__fmtvCaptureAck=message=>navigation.acknowledge(message,Date.now(),navigationOwned());
  }
  const ended=new Promise((resolve,reject)=>{child.on('error',reject);child.on('close',(code,signal)=>{closed=true;if(catalogArtwork)catalogArtwork.cancel();resolve({code,signal});});});
  function collect(list,x){if(!consume(x))return;list.push(x);if(data.interactive){while(list.length>1&&list.reduce((n,b)=>n+b.length,0)>65536)list.shift();if(list[0]?.length>65536)list[0]=list[0].subarray(-65536);}}
  child.stdout.on('data',x=>collect(out,x));child.stderr.on('data',x=>collect(err,x));
  // Vendor stderr chatter shares the capture budget; keep only our few renderer lines, with the latest timing summary last.
  child.stderr.on('data',x=>{const lines=(rasterPending+x.toString('latin1')).split('\n');rasterPending=lines.pop().slice(-512);for(const line of lines){if(!line.startsWith('fmtv-raster:'))continue;if(line.includes(' frames='))rasterSummary=line.slice(0,320);else if(line.startsWith('fmtv-raster: gpu_ms '))rasterSplit=line.slice(0,240);else if(rasterLines.length<6||/gpu=failed/.test(line))rasterLines.push(line.slice(0,200));}});
  child.stdio[4].on('error',()=>{});
  child.stdio[3].on('data',x=>{
   try{
   collect(receipts,x);pending+=x.toString();let pos;
   while((pos=pending.indexOf('\n'))>=0){const line=pending.slice(0,pos);pending=pending.slice(pos+1);const event=JSON.parse(line);
    emit(event);
    if(event.stage==='replacement-ready'){
     const current=identity(child.pid);
     if(ready||baseline().some(x=>x.exe===originals[2])||!same(current,childId)||current.uids.some(x=>x!==311)){ownedKill(childId,'SIGKILL');return;}
     ready=true;child.stdio[4].write('OWN_LAUNCHER\n');heart=setInterval(()=>{if(!closed)child.stdio[4].write('H');},500);
    }
    if(event.stage==='registration-returned')registered=event.result===0;
    if(event.stage==='first-frame')firstFrame=Date.now();
    if(event.stage==='first-frame'||event.stage==='redraw')nativeDrawing=ready&&registered;
    if(event.stage==='graphics-released'||event.stage==='shutdown-starting'||(event.stage==='session'&&event.action==='phase'&&event.detail!=='drawing')){nativeDrawing=false;if(catalogArtwork)catalogArtwork.cancel();}
    if(plexFinishing){
     if(event.stage==='graphics-released')plexReleased=true;
     if(event.stage==='unregister-returned'){if(!plexReleased||event.result!==0)throw Error('Plex unregister failed');plexUnregistered=true;}
     if(event.stage==='replacement-exit'){if(!plexReleased||!plexUnregistered)throw Error('Plex clean shutdown receipts absent');plexExited=true;}
     if(event.stage==='settings-forced-ownership-loss')throw Error('Plex forced ownership loss');
    }
    if(navigation&&!navigationComplete)try{navigation.handle(event);}catch(e){navigationFailure=e;ownedKill(childId,'SIGKILL');}
    if(settings&&!settingsComplete)try{settings.handle(event);}catch(e){settingsFailure=e;ownedKill(childId,'SIGKILL');}
    if(source&&!sourceComplete&&!source.completed)try{source.handle(event);}catch(e){sourceFailure=e;ownedKill(childId,'SIGKILL');}
    else if(source?.completed){
     // Ordinary exit after the native local finish key: window release, unregister, exit 0.
     if(event.stage==='graphics-released')sourceReleased=true;
     if(event.stage==='unregister-returned')sourceUnregistered=sourceReleased&&event.result===0;
     if(event.stage==='replacement-exit')sourceExited=sourceReleased&&sourceUnregistered;
     if(event.stage==='settings-forced-ownership-loss'||event.stage==='settings-close-refused-forced-exit')sourceFailure=Error('source trial forced exit');
    }
    if(settings&&settingsComplete){
     if(event.stage==='unregister-returned')settingsUnregistered=event.result===0;
     if(event.stage==='replacement-exit')settingsExited=true;
     if(event.stage==='settings-close-refused-forced-exit')settingsCloseRefused=true;
    }
    if(ui)ui.handle(event);
    if(broker)broker.handle(event);
    // After the broker: activation receipts are judged against its updated state.
    if(journey&&!journeyComplete&&!journey.completed)try{journey.handle(event);}catch(e){journeyFailure=e;ownedKill(childId,'SIGKILL');}
    else if(journey?.completed){
     // Ordinary exit after the native local finish key: window release, unregister, exit 0.
     if(event.stage==='graphics-released')journeyReleased=true;
     if(event.stage==='unregister-returned')journeyUnregistered=journeyReleased&&event.result===0;
     if(event.stage==='replacement-exit')journeyExited=journeyReleased&&journeyUnregistered;
     if(event.stage==='settings-forced-ownership-loss'||event.stage==='settings-close-refused-forced-exit')journeyFailure=Error('journey trial forced exit');
    }
    if(plexTrial&&!plexComplete)try{plexTrial.handle(event,Date.now());}catch(e){plexFailure=e;ownedKill(childId,'SIGKILL');}
    if(event.stage==='redraw'&&broker?.returnSent&&!broker.native)resumedGeneration=broker.generation+1;
    if(event.stage==='session'&&event.action==='wait-return'&&event.detail==='42')nativeSince=Date.now();
   }
   }catch(e){
    if(plexTrial)plexFailure=e;else if(settings)settingsFailure=e;else if(source)sourceFailure=e;else if(journey)journeyFailure=e;else navigationFailure=e;
    try{ownedKill(childId,'SIGKILL');}catch{/* Exit race: the outer controller still rejects and restores. */}
   }
  });
  const start=Date.now();let injected=false,capture=false,afterCapture=false;
  while(!closed&&(data.interactive||(plexTrial?Date.now()<plexTrial.deadline:journey?Date.now()-start<190000:Date.now()-start<(broker?(cycles===2?150000:90000):36000)))){
   if(baseline().some(x=>x.exe===originals[2]))throw Error('competing stock GUI');
   if(plexTrial){
    if(plexFailure)throw plexFailure;
    if(global.__fmtvHostGone())throw Error('Plex trial host disconnected');
    if(!plexStarted){
     const current=identity(child.pid);
     if((!same(current,childId)&&!same(current,spawnId))||!guardOwned()||broker?.failed)throw Error('Plex startup owner absent');
     admitMemory('plex-trial-startup',196608);
     if(!plexOwned()){if(Date.now()-start>=15000)throw Error('Plex startup timeout');await sleep(100);continue;}
     plexStarted=true;
    }
    if(plexTrial.tick(Date.now(),plexOwned())){plexComplete=true;break;}
    await sleep(100);continue; // Never inject global input or accept timer-only captures.
   }
   if(settings){
    if(settingsFailure)throw settingsFailure;
    if(global.__fmtvHostGone())throw Error('settings trial host disconnected');
    if(broker?.failed)throw Error('settings trial broker failed');
    if(settings.tick(Date.now(),settingsOwned())){settingsComplete=true;break;}
    await sleep(100);continue; // No global input, capture or Plex script in this mode.
   }
   if(source){
    if(sourceFailure)throw sourceFailure;
    if(global.__fmtvHostGone())throw Error('source trial host disconnected');
    // The broker marks itself failed on the session's normal final 'stop' row, which can
    // arrive before this tick sees the completed trial. Only an earlier failure is an error.
    if(broker?.failed&&!source.completed)throw Error('source trial broker failed');
    // The child exits right after its last receipt. Timers run before pipe reads, so let
    // buffered receipts arrive before judging a vanished process as lost ownership.
    let alive=sourceAlive();if(!alive){await sleep(300);alive=sourceAlive();}
    if(source.tick(Date.now(),alive&&nativeDrawing,alive)){sourceComplete=true;break;}
    await sleep(100);continue; // No global input, capture or Plex script in this mode.
   }
   if(journey){
    if(journeyFailure)throw journeyFailure;
    if(global.__fmtvHostGone())throw Error('journey trial host disconnected');
    // As for the source trial: the broker's failure on the normal final 'stop' row is
    // not an error once completed, and buffered receipts may outlive the child.
    if(broker?.failed&&!journey.completed)throw Error('journey trial broker failed');
    let alive=sourceAlive();if(!alive){await sleep(300);alive=sourceAlive();}
    if(journeyFailure)throw journeyFailure;
    if(journey.tick(Date.now(),alive&&nativeDrawing,alive)){journeyComplete=true;break;}
    await sleep(100);continue; // No global input, capture or Plex script in this mode.
   }
   if(navigation){
    if(navigationFailure)throw navigationFailure;
    if(global.__fmtvHostGone())throw Error('navigation capture host disconnected/failed');
    if(broker?.failed)throw Error('navigation broker failed');
    if(navigation.tick(Date.now(),navigationOwned())){navigationComplete=true;emit({stage:'navigation-completed',captures:navigation.captures,evidence:'injected-navigation-only'});break;}
    await sleep(100);continue; // Never enter the global input/Plex script below.
   }
   if(data.interactive){
    if(global.__fmtvStopRequested())break;
    if(global.__fmtvHostGone())throw Error('interactive host lease lost');
    if(firstFrame&&!capture){capture=true;emit({stage:'interactive-ready',stopPolicy:'host stop request or lease loss; no session deadline'});emit({stage:'capture-now'});}
    if(broker?.failed)throw Error('interactive native broker failed');
    await sleep(100);continue;
   }
   const exitDue=broker&&nativeSince&&!exitInjected&&Date.now()-nativeSince>=32000;
   if(exitDue&&(broker.current?.value.sessionId!==String(broker.timestamp)||broker.current?.value.sourceName!=='browser'||broker.status?.value.appId!=='42'||broker.status?.value.appStatus!=='started'))throw Error('Plex ownership changed before test exit');
   if(data.statusOnly&&data.fmtv&&firstFrame&&!capture&&Date.now()-firstFrame>=1500){capture=true;emit({stage:'capture-now'});}
   if(data.statusOnly&&firstFrame&&Date.now()-firstFrame>=8000)break;
   if(!data.statusOnly&&((firstFrame&&!injected&&Date.now()-firstFrame>=4000)||exitDue)){
    if(broker&&!exitDue&&Number(fs.readFileSync('/proc/meminfo','utf8').match(/^MemAvailable:\s+(\d+)/m)?.[1]||0)<196608)throw Error('memory floor before selection');
    const key=exitDue?(data.nativeBack?158:174):(broker?28:106);
    if(exitDue)exitInjected=true;else injected=true;
    const text=fs.readFileSync('/proc/bus/input/devices','utf8');const block=text.split('\n\n').find(x=>x.includes('Name="MStar Smart TV IR Receiver"'));
    if(!block||!/Handlers=.*\bevent1\b/.test(block))throw Error('IR device identity changed');
    const fd=fs.openSync('/dev/input/event1',fs.constants.O_WRONLY|fs.constants.O_NOFOLLOW),s=fs.fstatSync(fd);
    try{if(!s.isCharacterDevice()||s.rdev!==13*256+65)throw Error('wrong IR device');
     const send=v=>{const b=Buffer.alloc(32);b.writeUInt16LE(1,8);b.writeUInt16LE(key,10);b.writeInt32LE(v,12);if(fs.writeSync(fd,b)!==32)throw Error('short input write');};
     try{send(1);await sleep(80);}finally{send(0);}
    }finally{fs.closeSync(fd);}
    emit({stage:exitDue?(data.nativeBack?'synthetic-back-injected':'synthetic-exit-injected'):(broker?'synthetic-enter-injected':'synthetic-right-injected')});
    // Native Exit must now come from the captured key pair, not a coordinator call.
   }
   if(!capture&&((broker&&nativeSince&&Date.now()-nativeSince>=30000)||(!broker&&firstFrame&&Date.now()-firstFrame>=8000))){capture=true;emit({stage:'capture-now'});}
   if(broker&&exitInjected&&!afterCapture&&Date.now()-nativeSince>=35000){afterCapture=true;emit({stage:'capture-after-key'});}
   if(broker?.failed)break;
   if(broker?(nativeSince&&Date.now()-nativeSince>=40000):(firstFrame&&Date.now()-firstFrame>=18000)){
    if(cycle>=cycles)break;
    if(!broker.returnSent||broker.native||resumedGeneration!==cycle+1)throw Error('owned frame absent before repeat');
    emit({stage:'cycle-completed',cycle});++cycle;nativeSince=0;firstFrame=Date.now();
    injected=exitInjected=capture=afterCapture=false;
   }
   await sleep(100);
  }
  if(plexTrial&&!plexComplete)throw plexFailure||Error('Plex lifecycle incomplete');
  if(navigation&&!navigationComplete)throw navigationFailure||Error('navigation incomplete');
  if(settings&&!settingsComplete)throw settingsFailure||Error('settings trial incomplete');
  // The native exit may close the child before the next loop tick observes completion.
  if(source&&!sourceComplete&&!sourceFailure&&source.completed&&source.tick(Date.now(),false,false))sourceComplete=true;
  if(source&&!sourceComplete)throw sourceFailure||Error('source trial incomplete');
  if(journey&&!journeyComplete&&!journeyFailure&&journey.completed&&journey.tick(Date.now(),false,false))journeyComplete=true;
  if(journey&&!journeyComplete)throw journeyFailure||Error('journey trial incomplete');
  if(!data.interactive&&data.nativeExit&&!journey&&(!broker.returnSent||broker.native||resumedGeneration!==cycles+1))throw Error('expected owned return frame absent');
  if(plexTrial){
   if(!plexOwned()||!nativeDrawing||!child.stdio[6].writable)throw Error('Plex finish owner absent');
   plexFinishing=true;child.stdio[6].write('ui-plex-finish 2\n');
  }else if(!closed&&!source&&!journey)ownedKill(childId,'SIGTERM'); // The source and journey trials close their own window.
  const killTimer=setTimeout(()=>ownedKill(childId,'SIGKILL'),6000);
  let result;try{result=await ended;}finally{clearTimeout(killTimer);if(heart)clearInterval(heart);}
  if(plexTrial&&(plexFailure||!plexReleased||!plexUnregistered||!plexExited||result.code!==0||result.signal))throw Error('Plex trial child cleanup failed');
  // Ordinary SIGTERM stop: adapter release and UI close, then unregister; no forced settings exit.
  if(settings&&(settingsFailure||!settingsUnregistered||!settingsExited||settingsCloseRefused))throw Error('settings trial release/unregister receipts absent');
  if(source&&(sourceFailure||!sourceReleased||!sourceUnregistered||!sourceExited||result.code!==0||result.signal))throw Error('source trial child cleanup failed');
  if(journey&&(journeyFailure||!journeyReleased||!journeyUnregistered||!journeyExited||result.code!==0||result.signal))throw Error('journey trial child cleanup failed');
  const after=baseline(),lowerUnchanged=before.filter(x=>x.exe!==originals[2]).every(x=>same(after.find(y=>y.pid===x.pid),x));
  emit({stage:'trial-ended',result,lowerUnchanged,stockAbsent:!after.some(x=>x.exe===originals[2]),stdout:Buffer.concat(out).toString(),stderr:Buffer.concat(err).toString(),raster:rasterLines.concat(rasterSummary||[],rasterSplit||[]),receipts:Buffer.concat(receipts).toString()});
 }catch(e){emit({stage:'trial-error',message:e.message,raster:rasterLines.concat(rasterSummary||[],rasterSplit||[])});if(childId)ownedKill(childId,'SIGKILL');}
 finally{
  artworkStopped=true;nativeDrawing=false;
  if(catalogTimer)clearInterval(catalogTimer);
  if(catalogArtwork)await catalogArtwork.close();
  else if(artwork)await artwork.close();
  if(heart)clearInterval(heart);
  if(ui)await ui.close();
  const recovered=await restore(recovery);emit({stage:'stock-recovery',recovered});
  // A failed recovery is reported, never escalated into a power/reset action.
  if(leaseTimer)clearInterval(leaseTimer);
  if(guardOwned())process.kill(guardId.pid,'SIGTERM');
  for(let i=0;i<20&&guardOwned();++i)await sleep(100);
  if(recovered.ok&&!guardOwned()){
   const allowed=['replacement','startgui.sh','restore.cjs','child.json','watchdog.json','restart.claim',...(data.fmtv?['ui-child.json','guard.ready']:[]),...(data.interactive?['guard.lease','guard.lease.next']:[])];
   const entries=fs.readdirSync(stage);if(entries.some(x=>!allowed.includes(x)))throw Error('unexpected stage entry');
   for(const entry of entries)fs.unlinkSync(stage+'/'+entry);fs.rmdirSync(stage);emit({stage:'stage-removed'});
  }
 }
})().catch(e=>{emit({stage:'preparation-error',message:e.message});process.exitCode=1;});
