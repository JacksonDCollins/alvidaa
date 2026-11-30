'use strict';
// UI/data worker is not the APM owner. Only the native process can authorize
// an app handoff; ui-select carries its one-use owned-OK token.
const {fork}=require('node:child_process');
const path=require('node:path');
class NativeUI {
 constructor(send,options){this.send=send;this.options=options;this.generation=0;this.phase='starting';this.lastKey=0;this.selection=0;this.child=null;this.closing=false;}
 start(){
  if(this.child)throw new Error('UI worker already started');
  require('./fmtv/asset-check.cjs').verifyAssets(this.options.assets);
  const child=fork(path.join(__dirname,'fmtv/worker.cjs'),[],{stdio:['ignore','ignore','ignore','ipc'],execArgv:[],env:{...(process.env.TZ?{TZ:process.env.TZ}:{}),PATH:process.env.PATH||'/usr/bin:/bin',LD_LIBRARY_PATH:process.env.LD_LIBRARY_PATH||''}});
  this.child=child;
  return new Promise((resolve,reject)=>{
   let ready=false;const timer=setTimeout(()=>{reject(new Error('UI bootstrap timed out'));void this.close();},10000);
   const failed=()=>{clearTimeout(timer);if(!ready)reject(new Error('UI worker failed'));if(ready&&!this.closing)this.send('cancel\n');};
   child.on('error',failed);child.on('exit',failed);
   child.on('message',row=>{
    if(row?.event==='ready'){if(ready)return;ready=true;clearTimeout(timer);resolve();return;}
    if(!ready||!Number.isSafeInteger(row?.generation)||row.generation!==this.generation||this.phase!=='launcher')return;
    if(row.event==='frame'&&Number.isSafeInteger(row.sequence)&&row.sequence>0)this.send(`ui-redraw ${this.generation} ${row.sequence}\n`);
    if(row.event==='select'&&row.appId==='42'&&row.sequence===this.selection){this.selection=0;this.send(`ui-select ${this.generation} ${row.sequence} 42\n`);}
   });
   child.send({command:'init',options:this.options});
  });
 }
 handle(row){
  if(!this.child?.connected||this.closing)return;
  if(row.stage==='session'&&row.action==='phase'){
   if(!Number.isSafeInteger(row.generation)||row.generation<0)return;
   this.generation=row.generation;this.phase=row.detail;this.selection=0;
   this.child.send({command:this.phase==='launcher'?'resume':'pause',generation:this.generation});
  }else if(row.stage==='ui-key'&&this.phase==='launcher'&&row.generation===this.generation&&
    Number.isSafeInteger(row.sequence)&&row.sequence>this.lastKey&&Number.isInteger(row.key)&&row.key>=0&&row.key<7&&(row.down===0||row.down===1)){
   this.lastKey=row.sequence;if(row.down)this.selection=row.key===4?row.sequence:0;this.child.send({command:'key',generation:this.generation,sequence:row.sequence,key:row.key,down:row.down});
  }else if(row.stage==='ui-action-denied'&&this.phase==='launcher')this.child.send({command:'resume',generation:this.generation});
 }
 async close(){
  if(this.closing)return this.closed;this.closing=true;const child=this.child;if(!child)return;
  this.closed=new Promise(resolve=>{
   if(child.exitCode!==null||child.signalCode!==null){resolve();return;}
   const term=setTimeout(()=>child.kill('SIGTERM'),1500),kill=setTimeout(()=>child.kill('SIGKILL'),3000);
   child.once('exit',()=>{clearTimeout(term);clearTimeout(kill);resolve();});
   if(child.connected)child.send({command:'close'});else child.kill('SIGTERM');
  });return this.closed;
 }
}
module.exports={NativeUI};
