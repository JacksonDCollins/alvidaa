'use strict';
// One supervised input switch through the native Dock-tile path (stock VIDAA bar):
// initial read, normal-start request, current source equals the target, a 5 s
// hold under the transparent launcher OSD (graphics kept), an injected Home through the production
// Home route, launcher redraw at generation 2, then the native process closes its
// own window for the ordinary release/unregister exit (code 0).
// No vendor receipts, physical keys or screenshots are invented here.
const inputName=x=>typeof x==='string'&&/^(TV|AVS|HDMI[1-3])$/.test(x);
class SourceTrial {
 constructor(send,emit,now,{input=null,admit}){
  if(typeof admit!=='function'||(input!==null&&!inputName(input)))throw Error('source trial admission absent');
  Object.assign(this,{send,emit,admit,input,constructed:now,sentAt:null,initial:null,target:null,submitted:null,active:null,home:null,display:false,returned:null,completed:null,done:false});
 }
 handle(event){
  if(this.completed)return; // The native window close/stop that follows is the ordinary exit.
  if(event.stage==='source-trial-failed')throw Error('source trial failed: '+event.reason);
  if(['shutdown-starting','settings-forced-ownership-loss','source-trial-authority-absent'].includes(event.stage))throw Error('source trial ownership lost');
  if(event.stage==='session'&&(event.action==='failure'||event.action==='stop'))throw Error('source trial session ended: '+event.detail);
  if(event.stage==='session'&&event.action==='display'&&event.generation!==1){
   if(event.generation!==2||!this.home||this.display)throw Error('uncorrelated source return');
   this.display=true;
  }
  if(!String(event.stage).startsWith('source-trial-')||event.stage==='source-trial-finish-request')return;
  if(this.sentAt===null)throw Error('unexpected source trial receipt');
  if(event.stage==='source-trial-initial'){
   if(this.initial||typeof event.current!=='string'||!Array.isArray(event.inputs))throw Error('unexpected source initial read');
   if(this.input!==null&&!event.inputs.includes(this.input))throw Error('requested input not in the model input list');
   this.initial=event;this.target=this.input??event.current;
  }else if(event.stage==='source-trial-submitted'){
   if(!this.initial||this.submitted||event.input!==this.target||event.status!=='submitted'||!Number.isInteger(event.request)||event.request<=0)throw Error('source request not submitted');
   this.submitted=event;
  }else if(event.stage==='source-trial-active'){
   if(!this.submitted||this.active||event.input!==this.target||event.current!==this.target||!Number.isInteger(event.ms)||event.ms<0||event.ms>11000)throw Error('current source does not equal the requested input');
   this.active=event;
  }else if(event.stage==='source-trial-home'){
   if(!this.active||this.home||event.generation!==1||event.evidence!=='injected-test-input')throw Error('unexpected source Home');
   this.home=event;
  }else if(event.stage==='source-trial-returned'){
   if(!this.home||!this.display||this.returned||event.generation!==2||event.evidence!=='injected-test-input')throw Error('launcher return/redraw absent');
   this.returned=event;
  }else if(event.stage==='source-trial-completed'){
   if(!this.returned||this.completed||event.input!==this.target)throw Error('source completion mismatch');
   this.completed=event;
  }else throw Error('unknown source trial receipt');
 }
 // drawing: launcher owns Drawing (only required to start); alive: our process owns the TV.
 tick(now,drawing,alive){
  if(now<this.constructed||(this.sentAt===null&&now-this.constructed>=60000))throw Error('source trial startup timeout');
  if(this.completed){
   // No further control is sent: the native process is already closing its window.
   this.done=true;
   this.emit({stage:'source-trial-verified',input:this.target,initial:this.initial.current,request:this.submitted.request,activeMs:this.active.ms,
    returnedCurrent:this.returned.current,evidence:'native Dock tile path; later current-source read equals input; injected Home through the production Home route; supervised test input, not physical-remote qualification'});
   return true;
  }
  if(this.sentAt!==null&&now-this.sentAt>=60000)throw Error('source trial timeout');
  if(this.sentAt!==null&&!alive)throw Error('source trial owner absent');
  if(this.sentAt===null&&drawing){
   this.admit();this.sentAt=now;
   this.send(`ui-source-trial 1 ${this.input===null?'-':this.input}\n`);
  }
  return false;
 }
}
module.exports={SourceTrial};
