'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {spawn, fork} = require('node:child_process');
const {createInterface} = require('node:readline');
const {EventEmitter, once} = require('node:events');
const {runNativeSession} = require('./native-session.cjs');
const {build} = require('./build.cjs');
const {Runtime}=require('../fmtv/runtime.cjs');
const {prepareAssets}=require('../fmtv/assets.cjs');

// Behavioral P1015 contract simulator, NOT an ARM/firmware emulator.
class TVEmulator extends EventEmitter {
  constructor({binary, fault='none', launchTimeoutMs=1500, fmtv=false, alvidaa=false, assets, stateDirectory, apps, catalog, artRoot, network=false}={}) {
    super();
    assert.ok(['none','parental','consent','resources','timeshift','create','release',
      'reject','admission-timeout','activation-timeout','stale-state','wrong-app','wrong-generation',
      'wrong-return-app','missing-return','stock-owner'].includes(fault), 'unknown fault');
    this.directory=fs.mkdtempSync(path.join(os.tmpdir(),'alvidaa-tv-'));
    fs.chmodSync(this.directory,0o700);
    try { this.binary=binary||build(this.directory,{fmtv,alvidaa}); }
    catch(error){fs.rmSync(this.directory,{recursive:true,force:true});throw error;}
    this.image=path.join(this.directory,'frame.bmp');
    this.fault=fault;this.launchTimeoutMs=launchTimeoutMs;
    this.abort=new AbortController();this.log=[];this.sequence=0;this.revision=0;
    this.phase='starting';this.owner=null;this.generation=0;this.selected=0;this.frames=0;this.displayReady=false;
    this.source={kind:'source',sourceId:'idle'};this.returns=[];
    this.display=null;this.app=null;this.tickets=new Set();this.launches=0;
    this.services=Object.freeze({systemserver:true,tvmain:true,appManager:true,hisenseUI:fault==='stock-owner'});
    this.alvidaa=alvidaa;
    if(alvidaa){
      try{
        assert.ok(!artRoot||(!assets&&catalog),'--art-root requires a catalog and generated assets');
        this.assets=assets||require('../alvidaa/assets.cjs').prepareAssets(path.join(this.directory,'assets'),{catalog,artRoot});
        this.viewDirectory=path.join(this.directory,'native-view');fs.mkdirSync(this.viewDirectory,{mode:0o700});
        this.nativeState=stateDirectory||path.join(this.directory,'native-state');
        fs.mkdirSync(this.nativeState,{recursive:true,mode:0o700});
        const state=fs.lstatSync(this.nativeState);assert.ok(state.isDirectory()&&!state.isSymbolicLink()&&state.uid===process.getuid()&&!(state.mode&0o077),'private native state directory required');
        const packaged=path.join(this.assets,'catalog.json'),source=catalog&&assets?catalog:fs.existsSync(packaged)?packaged:null;
        const data=source?require('../alvidaa/catalog.cjs').readCatalog(source):{apps:apps||[{id:'42',name:'Plex'}],inputs:[{id:'sim-tv',name:'Live TV',connected:true},{id:'sim-hdmi1',name:'PlayStation 5',connected:true},{id:'sim-hdmi2',name:'HDMI 2',connected:false},{id:'sim-hdmi3',name:'Apple TV',connected:true},{id:'sim-usb',name:'USB',connected:false},{id:'sim-av',name:'AV',connected:false}]};
        const temporary=path.join(this.nativeState,`.catalog-${process.pid}-${Date.now()}`);
        fs.writeFileSync(temporary,JSON.stringify(data),{flag:'wx',mode:0o600});
        fs.renameSync(temporary,path.join(this.nativeState,'catalog.json'));
      }catch(error){fs.rmSync(this.directory,{recursive:true,force:true});throw error;}
    }else if(fmtv){
      try{
        this.assets=assets||prepareAssets(path.join(this.directory,'assets'));
        this.ui=new Runtime({directory:this.directory,assets:this.assets,stateDirectory,network,
          apps:apps||[{id:'42',title:'Plex'}],appIds:['42'],
          inputs:[{id:'sim-live',title:'Live TV',key:'live',connected:true},{id:'sim-hdmi3',title:'HDMI 3',connected:true}],
          redraw:()=>{if(this.display&&!this.display.stdin.destroyed)this.display.stdin.write('redraw\n');},
          dispatch:intent=>{if(intent.type!=='launch'||intent.id!=='42'||!this.displayReady||this.phase!=='launcher'||!this.display||this.display.stdin.destroyed)return false;this.display.stdin.write('app 42\n');return true;}});
      }catch(error){fs.rmSync(this.directory,{recursive:true,force:true});throw error;}
    }
  }
  record(event) {
    const entry={sequence:++this.sequence,simulated:true,...event};
    this.log.push(entry);if(this.log.length>512)this.log.shift();this.emit('event',entry);
  }
  snapshot() {
    return {simulated:true,profile:'55A7KAU/P1015 behavioral model',phase:this.phase,interface:this.alvidaa?'native-alvidaa':this.ui?'free-my-tv':'legacy',
      owner:this.owner,generation:this.generation,selected:this.selected,frames:this.frames,displayReady:this.displayReady,
      launches:this.launches,services:this.services,source:this.source,fault:this.fault,
      displayPid:this.display?.pid||null,appPid:this.app?.pid||null,ui:this.ui?.controller.view()||this.nativeUIState||null,log:this.log};
  }
  start() {
    assert.ok(!this.finished,'already started');
    const native={
      catalogue:async()=>{assert.ok(!this.services.hisenseUI,'launcher identity already owned by stock GUI');return [{appId:'42',appName:'Plex'}];},
      prepare:async appId=>{
        assert.equal(this.owner,'launcher');assert.equal(appId,'42');
        if(this.fault==='admission-timeout')return new Promise(()=>{});
        assert.ok(!['parental','consent','resources','timeshift'].includes(this.fault),`${this.fault} admission denied`);
        const ticket=Object.freeze({appId,generation:this.generation});this.tickets.add(ticket);
        this.record({event:'admitted',appId});return ticket;
      },
      launch:async ticket=>{
        assert.equal(this.owner,null,'display resources still owned');
        assert.ok(this.tickets.delete(ticket),'invalid/replayed admission ticket');
        this.launches++;this.record({event:'launch-request',appId:ticket.appId,generation:ticket.generation});
        if(this.fault==='reject')return false;
        const child=fork(path.join(__dirname,'plex-standin.cjs'),[],{stdio:['ignore','ignore','pipe','ipc']});
        this.app=child;this.owner='42';
        child.on('error',error=>{this.record({event:'app-error',failure:error.message});this.abort.abort();});
        child.on('message',message=>{
          if(message?.event!=='running'||message.appId!=='42'||message.generation!==ticket.generation)return;
          this.source={kind:'app',appId:this.fault==='wrong-app'?'foreign':'42'};
          this.record({event:'app-running',appId:this.source.appId,generation:ticket.generation});
        });
        child.on('close',(code,signal)=>{
          if(this.app===child)this.app=null;
          this.owner=null;this.source={kind:'source',sourceId:'idle'};
          this.record({event:'app-exited',appId:'42',code,signal,generation:ticket.generation});
          if(this.abort.signal.aborted||this.fault==='missing-return'||code!==0||signal)return;
          const intent={kind:'return',fresh:true,source:'owned-app-exit-route',
            appId:this.fault==='wrong-return-app'?'foreign':'42',
            generation:ticket.generation+(this.fault==='wrong-generation'?1:0),sequence:this.sequence};
          this.returns.push(intent);this.emit('return-intent');
        });
        child.send({command:'start',appId:'42',generation:ticket.generation,suppressReady:this.fault==='activation-timeout'});
        return true;
      },
      state:async()=>({fresh:true,revision:this.fault==='stale-state'?1:++this.revision,...this.source}),
      waitReturn:async({signal})=>{
        while(!this.returns.length)await once(this,'return-intent',{signal});
        return this.returns.shift();
      }
    };
    this.finished=runNativeSession({binary:path.join(path.dirname(this.binary),'session'),native,signal:this.abort.signal,launchTimeoutMs:this.launchTimeoutMs,
      emit:async event=>{this.phase=event.phase;if(event.generation)this.generation=event.generation;this.record(event);},
      runDisplay:options=>this.runDisplay(options)});
    return this.finished;
  }
  runDisplay({prepare,signal}) {
    assert.equal(this.owner,null,'another app still owns display');this.owner='launcher';
    const fault=['create','release'].includes(this.fault)?this.fault:'none';
    if(this.ui)this.ui.resume();
    const child=spawn(this.binary,[this.image,String(this.ui?0:this.selected),fault,'HOST-EMULATOR-ONLY',...(this.alvidaa?[this.assets,this.nativeState,this.viewDirectory]:this.ui?[this.assets,this.ui.scene]:[])],{stdio:['pipe','pipe','pipe']});
    this.display=child;
    return new Promise((resolve,reject)=>{
      let selection=null,done=null,stderr='',pending=false,startTimer;
      const cancel=()=>child.kill('SIGTERM');signal.addEventListener('abort',cancel,{once:true});
      const input=createInterface({input:child.stdout});
      child.stdin.on('error',error=>{if(error.code!=='EPIPE')this.record({event:'display-input-error',failure:error.message});});
      child.stderr.on('data',data=>{stderr=(stderr+data).slice(-2048);});
      startTimer=setTimeout(()=>{this.record({event:'display-start-timeout'});cancel();},5000);
      input.on('line',line=>{
        let message;try{message=JSON.parse(line);}catch{cancel();return;}
        if(message.event==='frame') {
          clearTimeout(startTimer);this.nativeUIState=message.ui||null;this.presentedRevision=message.uiRevision;this.frames++;this.selected=this.ui?this.ui.controller.index:message.selected;this.displayReady=true;
          this.record({event:'frame',selected:this.selected,frame:this.frames,missingGlyphs:message.missingGlyphs||0});
        } else if(message.event==='select'&&!pending) {
          pending=true;selection=message.appId;
          Promise.resolve().then(()=>prepare(selection)).catch(error=>{
            this.record({event:'admission-denied',failure:error.message});
          }).finally(()=>{if(!child.stdin.destroyed)child.stdin.write('handoff\n');});
        } else if(message.event==='done')done=message;
      });
      child.on('error',reject);
      child.on('close',(code,exitSignal)=>{
        clearTimeout(startTimer);input.close();signal.removeEventListener('abort',cancel);
        if(this.display===child){this.display=null;this.displayReady=false;}
        if(this.ui)this.ui.pause();
        const clean=code===0&&!exitSignal&&done?.cleanup===true&&done.liveResources===0;
        this.owner=clean?null:'uncertain';
        this.record({event:'display-released',clean,code,exitSignal,stderr});
        resolve({phase:'completed',selection,status:{closed:true,done:{cleanup:clean,result:done?.result??-1}}});
      });
    });
  }
  key(key,action='tap') {
    assert.ok(['up','down','left','right','select','back','home',...(this.alvidaa?['0','1','2','3','4','5','6','7','8','9']:[])].includes(key),'invalid key');
    assert.ok(['tap','press','release'].includes(action),'invalid key action');
    assert.ok(this.display&&!this.display.stdin.destroyed,'launcher does not own input');
    if(this.ui){this.ui.key(key,action);return;}
    this.display.stdin.write(`${action} ${key}\n`);
  }
  pointer(x,y,activate=false){if(this.alvidaa){assert.ok(this.displayReady&&this.phase==='launcher'&&this.display&&!this.display.stdin.destroyed&&Number.isInteger(x)&&Number.isInteger(y)&&x>=0&&x<1920&&y>=0&&y<1080,'native pointer unavailable');this.display.stdin.write(`pointer ${x} ${y} ${activate?1:0} ${this.presentedRevision}\n`);return true;}assert.ok(this.ui&&this.displayReady&&this.phase==='launcher'&&this.presentedRevision===this.ui.revision,'native pointer unavailable');return this.ui.pointer(x,y,activate);}
  returnFromApp() {
    assert.ok(this.app&&this.phase==='native','no active owned app');
    this.record({event:'owned-exit-request',appId:'42',generation:this.generation});
    this.app.send({command:'exit'});
  }
  async close() {
    if(this.closing)return this.closing;
    this.closing=(async()=>{
      this.abort.abort();
      await Promise.all([this.display,this.app].filter(Boolean).map(child=>new Promise(resolve=>{
        const timer=setTimeout(()=>child.kill('SIGKILL'),2000);
        child.once('close',()=>{clearTimeout(timer);resolve();});child.kill('SIGTERM');
      })));
      if(this.finished)await this.finished;
      if(this.ui)await this.ui.close();
      fs.rmSync(this.directory,{recursive:true,force:true});
    })();return this.closing;
  }
}
module.exports={TVEmulator};
