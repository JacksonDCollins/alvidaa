'use strict';
// The privileged supervisor remains outside this process. Drop before loading
// the UI, feed code, fonts metadata or any operator-provided configuration.
const fs=require('node:fs');
if(!process.send)process.exit(125);
if(process.getuid()===0){process.setgroups([]);process.setgid(311);process.setuid(311);}
const status=fs.readFileSync('/proc/self/status','utf8');
for(const name of ['CapEff','CapPrm','CapAmb'])if(!new RegExp('^'+name+':\\s+0+$','m').test(status))process.exit(125);
process.umask(0o077);
const {Runtime}=require('./runtime.cjs');
let runtime,generation=0,sequence=0,keyToken=0,closing=false;
function emit(row){if(process.connected)process.send(row);}
async function close(){if(closing)return;closing=true;if(runtime)await runtime.close();process.exit(0);}
function fail(){emit({event:'failed'});void close();}
process.on('uncaughtException',fail);process.on('unhandledRejection',fail);
process.on('disconnect',()=>void close());process.on('SIGTERM',()=>void close());
process.on('message',message=>{
 try{
  if(closing)return;
  if(!message||JSON.stringify(message).length>65536)throw new Error('invalid UI message');
  if(message.command==='close'){void close();return;}
  if(message.command==='init'){
   if(runtime)throw new Error('duplicate initialization');
   runtime=new Runtime({...message.options,appIds:['42'],inputIds:[],settings:false,
    redraw:()=>emit({event:'frame',generation,sequence:++sequence}),
    dispatch:intent=>{if(intent.type!=='launch'||intent.id!=='42'||!keyToken)return false;emit({event:'select',generation,sequence:keyToken,appId:'42'});keyToken=0;return true;}});
   runtime.resume();emit({event:'ready'});return;
  }
  if(!runtime||!Number.isSafeInteger(message.generation)||message.generation<generation)return;
  if(message.command==='pause'){generation=message.generation;keyToken=0;runtime.pause();return;}
  if(message.command==='resume'){generation=message.generation;keyToken=0;runtime.resume();return;}
  if(message.command==='key'&&message.generation===generation&&Number.isSafeInteger(message.sequence)&&message.sequence>0&&
      Number.isInteger(message.key)&&message.key>=0&&message.key<7&&(message.down===0||message.down===1)){
   keyToken=message.down===1&&message.key===4?message.sequence:0;
   runtime.key(['up','down','left','right','select','back','home'][message.key],message.down?'press':'release');keyToken=0;
  }
 }catch{fail();}
});
