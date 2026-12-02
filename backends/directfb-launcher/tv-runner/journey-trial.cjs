'use strict';
// One supervised multi-action journey in ONE native process on the normal
// production UI and session (source supervisor and app broker both live):
//  1 view the current external input (source-trial stages), 3 s hold, injected Home, redraw
//  2 launch Plex (42) through its Apps tile, activation, 8 s hold, owned exit, redraw
//  3 view the same input again, 3 s hold, injected Home, redraw
//  4 launch 9Now (1671), activation, 8 s hold, owned exit, redraw
// then one local finish request: the native process closes its own window for
// the ordinary release/unregister exit (code 0). Each step advances the launcher
// generation by one. No vendor receipts, physical keys or screenshots are invented.
const appId=x=>typeof x==='string'&&/^[1-9][0-9]{0,15}$/.test(x);
const inputName=x=>typeof x==='string'&&/^(AVS|HDMI[1-3])$/.test(x);
class JourneyTrial {
 constructor(send,emit,now,{broker,admit,apps=['42','1671'],boundMs=150000}){
  if(!broker||typeof admit!=='function'||!Array.isArray(apps)||apps.length!==2||!apps.every(appId))throw Error('journey trial admission absent');
  Object.assign(this,{send,emit,broker,admit,apps,boundMs,constructed:now,deadline:null,input:null,step:0,stepGeneration:0,sentAt:0,
   drawing:0,frame:0,source:null,app:null,refusal:null,finishSent:false,completed:false,done:false,failed:false});
 }
 plan(step){return step===1||step===3?{kind:'source',target:step===1?null:this.input}:{kind:'app',target:this.apps[step===2?0:1]};}
 fail(reason){
  if(!this.failed){this.failed=true;this.emit({stage:'journey-failed',step:this.step,reason});}
  throw Error('journey failed at step '+this.step+': '+reason);
 }
 handle(e){
  if(this.completed)return; // The native window close/stop that follows is the ordinary exit.
  if(e.stage==='journey-failed'){this.failed=true;throw Error('journey failed at step '+e.step+': '+e.reason);} // Native receipt, already emitted.
  if(e.stage==='native-model-refused'||e.stage==='native-model-command-refused')this.refusal=e.reason||e.stage;
  if(e.stage==='journey-command-refused')this.fail('command-refused:'+e.reason);
  if(e.stage==='source-trial-failed')this.fail('source:'+e.reason);
  if(e.stage==='source-select'&&e.admitted===false)this.fail('source-select-refused'+(this.refusal?':'+this.refusal:''));
  // Source-step evidence is a set, not a sequence: the session rows (prepare,
  // launch, wait-return) interleave with the source-trial-* receipts in any order.
  if(e.stage==='source-select'&&e.admitted===true){
   if(!this.source||this.source.admitted||e.generation!==this.stepGeneration)this.fail('unexpected-source-select');
   this.source.admitted=true;
  }
  if(e.stage==='source-osd-transparent'){
   if(!this.source||e.generation!==this.stepGeneration)this.fail('unexpected-source-osd');
   this.source.transparent=true;
  }
  if(e.stage==='source-osd-restored'){
   if(!this.source||!this.source.transparent||e.generation!==this.stepGeneration+1)this.fail('unexpected-source-osd-restore');
   this.source.restored=true;
  }
  if(['shutdown-starting','settings-forced-ownership-loss','journey-trial-authority-absent','source-trial-authority-absent'].includes(e.stage))this.fail('ownership-lost:'+e.stage);
  if(e.stage==='session'){
   if(e.action==='refused')this.fail('session-refused:'+e.detail+(this.refusal?':'+this.refusal:''));
   if(e.action==='failure'||e.action==='stop')this.fail('session-ended:'+e.detail+(this.refusal?':'+this.refusal:''));
   if(e.action==='display'){
    if(!Number.isInteger(e.generation)||e.generation<this.drawing)this.fail('display-generation');
    if(this.step&&e.generation!==this.stepGeneration&&e.generation!==this.stepGeneration+1)this.fail('uncorrelated-display');
    if(this.app&&e.generation===this.stepGeneration+1){
     if(!this.app.exit||!this.broker.returnSent||this.broker.native)this.fail('uncorrelated-native-return');
     this.app.returned=true;
    }
    this.drawing=e.generation;
   }
   if(e.action==='wait-return'){
    if(this.source){
     // The source session reaches Native before or after source-trial-submitted/active.
     if(e.generation!==this.stepGeneration||typeof e.detail!=='string'||!e.detail.startsWith('source:')||this.source.native||
        (this.source.target!==null&&e.detail!=='source:'+this.source.target))this.fail('unexpected-source-activation');
     this.source.native=e.detail.slice(7);
    }else{
     // App selection receipt and activation are both required by tick(), in either order.
     if(!this.app||e.generation!==this.stepGeneration||e.detail!==this.app.target||!this.broker.native||this.app.nativeAt!==null)this.fail('unexpected-activation');
     this.app.nativeAt=Date.now();
    }
   }
  }
  if(e.stage==='journey-frame'){
   if(!Number.isInteger(e.generation)||e.generation!==this.drawing)this.fail('frame-generation');
   this.frame=e.generation;
  }
  if(e.stage==='journey-app-selected'){
   if(!this.app||this.app.selected||e.step!==this.step||e.generation!==this.stepGeneration||e.app!==this.app.target)this.fail('unexpected-app-selection');
   this.app.selected=true;
  }
  if(String(e.stage).startsWith('source-trial-')){
   const s=this.source;
   if(!s)this.fail('unexpected-source-receipt');
   if(e.stage==='source-trial-initial'){
    if(s.initial||typeof e.current!=='string'||!Array.isArray(e.inputs))this.fail('source-initial');
    if(this.step===1&&!inputName(e.current))this.fail('current-input-not-external');
    s.initial=e;s.target=s.target??e.current;
    if(!e.inputs.includes(s.target))this.fail('input-not-listed');
   }else if(e.stage==='source-trial-submitted'){
    if(!s.initial||s.submitted||e.input!==s.target||e.status!=='submitted')this.fail('source-not-submitted');
    s.submitted=e;
   }else if(e.stage==='source-trial-active'){
    if(!s.submitted||s.active||e.input!==s.target||e.current!==s.target)this.fail('source-not-active');
    s.active=e;
   }else if(e.stage==='source-trial-home'){
    if(!s.active||s.home||e.generation!==this.stepGeneration||e.evidence!=='injected-test-input')this.fail('source-home');
    s.home=e;
   }else if(e.stage==='source-trial-returned'){
    if(!s.home||s.returned||e.generation!==this.stepGeneration+1)this.fail('source-return');
    s.returned=e;
   }else if(e.stage==='source-trial-completed'){
    if(!s.returned||s.completed||e.input!==s.target)this.fail('source-completion');
    s.completed=e;
    if(this.step===1)this.input=s.target;
   }else this.fail('unknown-source-receipt');
  }
 }
 begin(now){
  const next=this.step+1,{kind,target}=this.plan(next);
  this.admit();
  this.step=next;this.stepGeneration=this.drawing;this.sentAt=now;this.source=null;this.app=null;
  if(kind==='source'){
   this.source={target,initial:null,submitted:null,active:null,home:null,returned:null,completed:null,admitted:false,transparent:false,native:null,restored:false};
   this.send(`ui-journey-source ${this.drawing} ${next} ${target??'-'}\n`);
  }else{
   this.app={target,selected:false,nativeAt:null,exit:false,returned:false};
   this.send(`ui-journey-app ${this.drawing} ${next} ${target}\n`);
  }
 }
 // drawing: the launcher owns a drawn frame; alive: our process owns the TV.
 tick(now,drawing,alive){
  if(this.completed){this.done=true;return true;}
  if(now<this.constructed)this.fail('clock');
  if(this.deadline===null){
   if(now-this.constructed>=60000)this.fail('startup-timeout');
   if(!drawing||!this.drawing||this.frame!==this.drawing)return false;
   this.deadline=now+this.boundMs;
   this.begin(now);return false;
  }
  if(now>=this.deadline)this.fail('timeout');
  if(!alive)this.fail('owner-absent');
  if(this.broker.failed)this.fail('broker-failed'+(this.refusal?':'+this.refusal:''));
  const settled=drawing&&this.drawing===this.stepGeneration+1&&this.frame===this.drawing;
  if(this.source){
   if(!this.source.completed){if(now-this.sentAt>=45000)this.fail('source-step-timeout');return false;}
   if(!settled)return false;
   const s=this.source;
   // The whole set, whatever order the session rows and source receipts arrived in.
   if(!s.admitted||!s.transparent||s.native!==s.target||!s.restored){
    if(now-this.sentAt>=45000)this.fail('source-evidence-incomplete:'+['admitted','transparent','native','restored'].filter(k=>k==='native'?s.native!==s.target:!s[k]).join(','));
    return false;
   }
   this.emit({stage:'journey-step',step:this.step,kind:'source',target:this.source.target,result:'ok'});
  }else if(this.app){
   const a=this.app;
   if(!a.selected){if(now-this.sentAt>=5000)this.fail('app-selection-timeout');return false;}
   if(a.nativeAt===null){if(now-this.sentAt>=30000)this.fail('activation-timeout'+(this.refusal?':'+this.refusal:''));return false;}
   if(!a.exit){
    if(now-a.nativeAt>=8000&&!this.broker.pending){
     this.admit();
     if(!this.broker.requestExit())this.fail('owned-exit-refused');
     a.exit=now;this.emit({stage:'journey-exit-request',step:this.step,appId:a.target,generation:this.stepGeneration,evidence:'explicit-test-request; not a vendor key receipt'});
    }
    return false;
   }
   if(!a.returned||!settled){if(now-a.exit>=20000)this.fail('return-redraw-timeout');return false;}
   this.emit({stage:'journey-step',step:this.step,kind:'app',target:a.target,result:'ok'});
  }
  this.source=this.app=null;
  if(this.step<4){this.begin(now);return false;}
  this.admit();this.finishSent=true;this.completed=true;
  this.send(`ui-journey-finish ${this.drawing}\n`);
  this.emit({stage:'journey-completed',steps:4,input:this.input,apps:this.apps,generation:this.drawing,
   evidence:'native Dock/Apps tile paths; injected Home and owned app exits; supervised test input, not physical-remote qualification'});
  return false;
 }
}
module.exports={JourneyTrial};
