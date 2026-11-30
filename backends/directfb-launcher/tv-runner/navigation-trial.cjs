'use strict';
// Private-FD screenshot trial only; not remote-control or launch qualification.
class NavigationTrial {
 constructor(send,emit,now,{id,admit}){
  if(!/^[a-f0-9]{32}$/.test(id)||typeof admit!=='function')throw Error('navigation admission absent');
  Object.assign(this,{send,emit,started:now,id,admit,generation:0,step:0,sent:0,frame:null,ackRevision:0,sentAt:0,pending:null,captures:[],done:false});
 }
 handle(event){
  if(['focus-lost','release-request','graphics-released','shutdown-starting'].includes(event.stage)||(event.stage==='session'&&event.action==='phase'&&(event.detail!=='launcher'||event.generation!==1)))throw Error('navigation ownership lost');
  if(!['navigation-frame','navigation-step'].includes(event.stage))return;
  const s=event.status;
  if(event.generation!==1||!s||!Number.isInteger(s.revision)||s.revision<1||s.shortcut!==0||s.index!==0||s.idle!==false)throw Error('unexpected navigation state');
  if(!this.generation){
   if(event.stage!=='navigation-frame'||s.navigationStep!==0||s.page!==0)throw Error('fresh Dock frame absent');
   this.generation=event.generation;
  }
  if(event.stage==='navigation-step'){
   if(this.pending||this.sent!==this.step+1||event.step!==this.sent||s.navigationStep!==this.sent||s.page!==(this.sent<=2?1:2))throw Error('unexpected navigation receipt');
   this.step=this.sent;this.ackRevision=s.revision;this.frame=null;
  }else{
   if(s.navigationStep!==this.step||s.page!==(this.step===0?0:this.step<=2?1:2)||this.frame&&s.revision<this.frame.revision)throw Error('unexpected navigation frame');
   if(s.revision>this.ackRevision)this.frame=s;
  }
 }
 check(now,owned){
  if(now<this.started||now-this.started>=65000)throw Error('navigation trial timeout');
  if(this.generation&&!owned)throw Error('navigation owner absent');
  if(this.pending&&now-this.pending.at>=25000)throw Error('navigation capture acknowledgment timeout');
  if(this.sent&&(!this.frame||this.sent>this.step)&&now-this.sentAt>=3000)throw Error('navigation receipt/redraw timeout');
 }
 request(now){
  this.admit();
  const phase=this.step===0?'dock':'apps';
  // Clock/artwork may redraw. This is a displayed revision lower bound, NOT exact pixel-frame identity.
  const request={requestId:this.id+':'+phase,phase,generation:this.generation,step:this.step,page:this.frame.page,shortcut:0,index:0,minDisplayedRevision:this.frame.revision};
  this.pending={request,at:now};
  this.emit({stage:this.step===0?'capture-now':'capture-after-key',request,evidence:'injected-navigation-only'});
 }
 acknowledge(message,now,owned){
  this.check(now,owned);
  if(this.done||!this.pending||message.type!=='capture-ack'||message.ok!==true)throw Error('unexpected/failed capture acknowledgment');
  const expected=this.pending.request,actual=message.request;
  if(!actual||Object.keys(actual).length!==Object.keys(expected).length||Object.keys(expected).some(k=>actual[k]!==expected[k]))throw Error('capture acknowledgment mismatch');
  if(!this.frame||this.frame.revision<expected.minDisplayedRevision||this.frame.page!==expected.page||this.step!==expected.step)throw Error('capture view lost');
  const images=message.images;
  for(const kind of ['png','jpeg']){
   const image=images?.[kind];
   if(!image||!Number.isInteger(image.bytes)||image.bytes<=0||image.bytes>(kind==='png'?16*1024*1024:18000)||!/^[a-f0-9]{64}$/.test(image.sha256)||kind==='png'&&(image.width!==1920||image.height!==1080))throw Error('positive image receipt absent');
  }
  this.admit(); // Identity, stock absence and the 196608 KiB renderer floor at acceptance.
  this.captures.push({request:expected,images});this.pending=null;
  this.emit({stage:'navigation-capture-accepted',request:expected,images});
 }
 tick(now,owned){
  this.check(now,owned);
  if(!owned||!this.frame||this.pending)return false;
  if(this.step===0&&this.captures.length===0){this.request(now);return false;}
  if(this.step===4){
   if(this.captures.length===1){this.request(now);return false;}
   if(this.captures.length!==2)throw Error('capture receipts absent');
   this.admit();this.done=true;return true;
  }
  if(this.sent===this.step&&now-this.sentAt>=80){
   this.admit();this.sent=this.step+1;this.sentAt=now;this.frame=null;
   this.send(`ui-navigation ${this.generation} ${this.sent} ${this.sent<=2?1:4} ${this.sent%2}\n`);
  }
  return false;
 }
}
module.exports={NavigationTrial};
