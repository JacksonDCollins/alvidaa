'use strict';
// One supervised volume step through the native Controller/adapter path:
// read R, set T=R+/-1 (or the operator target), read back, then the takeover
// stops the process through the ordinary SIGTERM release/unregister path.
// No key events, screenshots, app/source actions or vendor receipts are invented.
const integer=(x,min,max)=>Number.isInteger(x)&&x>=min&&x<=max;
class SettingsTrial {
 constructor(send,emit,now,{expect=null,target=null,admit}){
  if(typeof admit!=='function'||(expect!==null&&!integer(expect,0,100))||(target!==null&&!integer(target,0,100)))throw Error('settings trial admission absent');
  Object.assign(this,{send,emit,admit,expect,target,started:now,sent:false,read:null,set:null,readback:null,completed:null,done:false});
 }
 handle(event){
  if(['focus-lost','release-request','graphics-released','shutdown-starting','settings-forced-ownership-loss'].includes(event.stage)||(event.stage==='session'&&event.action==='phase'&&(event.detail!=='launcher'||event.generation!==1)))throw Error('settings trial ownership lost');
  if(event.stage==='settings-trial-failed')throw Error('settings trial failed: '+event.reason);
  if(!String(event.stage).startsWith('settings-trial-'))return;
  if(!this.sent||event.name!=='volume')throw Error('unexpected settings trial receipt');
  if(event.stage==='settings-trial-read'){
   if(this.read||!integer(event.value,0,100)||(this.expect!==null&&event.value!==this.expect))throw Error('unexpected settings read');
   this.read=event;
  }else if(event.stage==='settings-trial-set'){
   const want=this.target!==null?this.target:null;
   if(!this.read||this.set||!integer(event.requested,0,100)||Math.abs(event.requested-this.read.value)!==1||(want!==null&&event.requested!==want)||event.status!==0||event.result!=='succeeded')throw Error('settings set not verified');
   this.set=event;
  }else if(event.stage==='settings-trial-readback'){
   if(!this.set||this.readback||event.value!==this.set.requested)throw Error('settings readback mismatch');
   this.readback=event;
  }else if(event.stage==='settings-trial-completed'){
   if(!this.readback||this.completed||event.before!==this.read.value||event.after!==this.readback.value)throw Error('settings completion mismatch');
   this.completed=event;
  }else throw Error('unknown settings trial receipt');
 }
 tick(now,owned){
  if(now<this.started||now-this.started>=60000)throw Error('settings trial timeout');
  if(this.sent&&!owned)throw Error('settings trial owner absent');
  if(this.completed){
   this.admit();this.done=true;
   this.emit({stage:'settings-trial-verified',name:'volume',before:this.read.value,after:this.readback.value,setterStatus:this.set.status,evidence:'native Controller/adapter step; status 0 plus later getter; supervised test input, not physical-remote qualification'});
   return true;
  }
  if(!this.sent&&owned){
   this.admit();this.sent=true;
   this.send(`ui-settings-trial 1 ${this.expect===null?'-':this.expect} ${this.target===null?'-':this.target}\n`);
  }
  return false;
 }
}
module.exports={SettingsTrial};
