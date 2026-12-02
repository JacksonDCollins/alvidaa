'use strict';
// Finite supervised navigation to one app tile (42 = Plex, the original trial),
// then the existing owned exit path. No vendor callbacks, authentication
// receipts, key events or screenshots invented. Plex holds 32 s, other apps 8 s.
class PlexTrial {
 constructor(send, emit, now, {broker, admit, appId='42'}) {
  if (!broker || typeof admit !== 'function') throw Error('Plex trial admission absent');
  if (typeof appId !== 'string' || !/^[1-9][0-9]{0,15}$/.test(appId)) throw Error('invalid trial app');
  Object.assign(this,{send,emit,broker,admit,appId,holdMs:appId==='42'?32000:8000,started:now,deadline:now+300000,step:0,sent:0,sentAt:now,index:0,sentIndex:0,finalStep:0,frame:null,nativeAt:null,exit:false,returned:false,done:false});
 }
 handle(e, now) {
  if(e.stage==='session' && e.action==='wait-return') {
   if(e.generation!==1 || e.detail!==this.appId || !this.finalStep || this.step!==this.finalStep || !this.broker.native || this.nativeAt!==null) throw Error('unexpected Plex activation');
   this.nativeAt=now;
  }
  if(e.stage==='session' && e.action==='display' && e.generation!==1) {
   if(e.generation!==2 || !this.exit || !this.broker.returnSent || this.broker.native) throw Error('uncorrelated native return');
   this.returned=true;this.frame=null;
  }
  if(!['plex-trial-step','plex-trial-frame'].includes(e.stage))return;
  const s=e.status;
  if(!s || !Number.isInteger(s.revision) || s.revision<1 || s.idle!==false || s.shortcut!==0 || !Number.isInteger(s.index) || s.index<0 || s.index>=128) throw Error('unexpected Plex view');
  if(e.stage==='plex-trial-step') {
   if(e.generation!==1 || e.evidence!=='injected-test-input' || e.step!==this.sent || this.sent!==this.step+1 || s.plexStep!==this.sent || s.index!==this.sentIndex || s.page!==(this.sent<=2?1:2) || this.sent===this.finalStep&&s.selectedApp!==this.appId) throw Error('unexpected Plex test input receipt');
   this.step=this.sent;this.index=this.sentIndex;this.frame=null;this.revision=s.revision;
  } else {
   if(s.index!==this.index)throw Error('unexpected Plex focus');
   if(e.generation===2) {
    if(!this.returned || !this.broker.returnSent || this.broker.native || !this.finalStep || s.plexStep!==this.finalStep || s.page!==2 || s.selectedApp!==this.appId || s.revision<=this.revision) throw Error('restored Plex view absent');
   } else if(e.generation!==1 || this.returned || s.plexStep!==this.step || s.page!==(this.step===0?0:this.step<=2?1:2) || this.step===this.finalStep&&this.finalStep) throw Error('unexpected Plex frame');
   if(this.frame && s.revision<this.frame.revision)throw Error('Plex frame replay');
   if(!this.revision || s.revision>this.revision)this.frame=s;
  }
 }
 tick(now, owned) {
  if(now<this.started || now>=this.deadline)throw Error('Plex trial timeout');
  if(!owned || this.broker.failed)throw Error('Plex trial ownership lost');
  if(this.sent && (!this.finalStep||this.step<this.sent) && (!this.frame||this.step<this.sent) && now-this.sentAt>=3000)throw Error('Plex input receipt/redraw timeout');
  if(this.returned && this.frame) {
   this.admit();this.done=true;
   this.emit({stage:this.appId==='42'?'plex-trial-completed':'app-trial-completed',appId:this.appId,generation:2,status:this.frame,evidence:'injected-test-input; correlated-owned-native-return; no screenshot or physical-remote qualification'});
   return true;
  }
  if(this.nativeAt!==null) {
   if(!this.exit && now-this.nativeAt>=this.holdMs && !this.broker.pending) {
    this.admit();
    if(!this.broker.requestExit())throw Error('owned Plex exit request refused');
    this.exit=true;this.emit({stage:'plex-trial-exit-request',appId:this.appId,generation:1,evidence:'explicit-test-request; not a vendor key receipt'});
   }
   return false;
  }
  if(!this.finalStep && this.frame && this.sent===this.step && now-this.sentAt>=80) {
   if(this.step>=259)throw Error('Plex traversal exhausted');
   this.sentIndex=this.index;
   if(this.step>=4 && this.step%2===0) {
    if(this.frame.selectedApp===this.appId)this.finalStep=this.step+1;
    else if(++this.sentIndex>=128)throw Error('Plex traversal exhausted');
   }
   this.admit();this.sent=this.step+1;this.sentAt=now;this.frame=null;
   this.send(`ui-plex-trial 1 ${this.sent}\n`);
  }
  return false;
 }
}
module.exports={PlexTrial};
