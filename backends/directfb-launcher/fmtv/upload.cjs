'use strict';
// Bounded private-SSH staging into a freshly owned RAM directory. No archive
// extraction, executable callbacks, network URLs or caller-selected roots.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
class Upload {
 constructor(){this.pending=null;}
 // The default 30 s deadline is for a live takeover; pre-takeover staging may request up to 180 s.
 begin(directory,records,deadlineMs=30000){
  if(this.pending||!Array.isArray(records)||!records.length||records.length>512||!Number.isSafeInteger(deadlineMs)||deadlineMs<1000||deadlineMs>180000)throw new Error('invalid UI upload');
  const uid=process.getuid(),gid=uid===0?311:process.getgid(),parent=fs.lstatSync(path.dirname(directory));
  if(!parent.isDirectory()||parent.uid!==uid||(parent.mode&0o022))throw new Error('unsafe upload parent');
  const names=new Set();let total=0;
  const files=records.map(r=>{
   if(typeof r?.name!=='string'||r.name.length>240||!r.name.split('/').every(p=>/^[A-Za-z0-9_.-]+$/.test(p)&&p!=='.'&&p!=='..')||!['assets','backends','tools'].includes(r.name.split('/')[0])||names.has(r.name)||!Number.isSafeInteger(r.bytes)||r.bytes<1||r.bytes>32*1024*1024||!/^[a-f0-9]{64}$/.test(r.sha256)||![0o440,0o550].includes(r.mode)||(r.mode===0o550&&r.name!=='assets/image-asset'))throw new Error('invalid UI file manifest');
   names.add(r.name);total+=r.bytes;return {name:r.name,bytes:r.bytes,sha256:r.sha256,mode:r.mode};
  });
  if(total>64*1024*1024)throw new Error('UI upload budget');
  fs.mkdirSync(directory,{mode:0o750});fs.chmodSync(directory,0o750);fs.chownSync(directory,uid,gid);
  return new Promise((resolve,reject)=>{
   this.pending={directory,files,total,uid,gid,index:0,used:0,fd:null,hash:null,resolve,reject,timer:setTimeout(()=>this.timeout(),deadlineMs)};
  });
 }
 timeout(){const p=this.pending;if(!p)return;const received=p.files.slice(0,p.index).reduce((n,r)=>n+r.bytes,0)+p.used;this.fail(new Error(`UI upload timed out (files=${p.index}/${p.files.length}, bytes=${received}/${p.total})`));}
 fail(error){const p=this.pending;if(!p)return;this.pending=null;clearTimeout(p.timer);if(p.fd!==null)fs.closeSync(p.fd);p.reject(error);}
 end(){if(this.pending)this.fail(new Error('UI upload disconnected'));}
 accept(message){
  const p=this.pending;if(!p)throw new Error('unexpected upload packet');
  try{
   if(message?.type==='end'){
    if(p.fd!==null||p.index!==p.files.length)throw new Error('incomplete UI upload');
    this.pending=null;clearTimeout(p.timer);p.resolve();return;
   }
   if(message?.type!=='file'||message.index!==p.index||message.offset!==p.used||typeof message.data!=='string'||!message.data.length||message.data.length>65536)throw new Error('invalid UI upload packet');
   const record=p.files[p.index];if(!record)throw new Error('excess UI file');
   const bytes=Buffer.from(message.data,'base64');if(bytes.toString('base64')!==message.data||p.used+bytes.length>record.bytes)throw new Error('invalid UI file bytes');
   if(p.fd===null){
    let dir=p.directory;for(const component of record.name.split('/').slice(0,-1)){
     dir=path.join(dir,component);try{fs.mkdirSync(dir,{mode:0o750});fs.chmodSync(dir,0o750);fs.chownSync(dir,p.uid,p.gid);}catch(error){if(error.code!=='EEXIST')throw error;const s=fs.lstatSync(dir);if(!s.isDirectory()||s.uid!==p.uid||(s.mode&0o022))throw new Error('unsafe UI directory');}
    }
    p.fd=fs.openSync(path.join(p.directory,record.name),fs.constants.O_WRONLY|fs.constants.O_CREAT|fs.constants.O_EXCL|fs.constants.O_NOFOLLOW,0o600);p.hash=crypto.createHash('sha256');
   }
   fs.writeFileSync(p.fd,bytes);p.hash.update(bytes);p.used+=bytes.length;
   if(p.used===record.bytes){
    if(p.hash.digest('hex')!==record.sha256)throw new Error('UI upload integrity mismatch');
    fs.fchmodSync(p.fd,record.mode);fs.fchownSync(p.fd,p.uid,p.gid);fs.fsyncSync(p.fd);fs.closeSync(p.fd);p.fd=null;p.hash=null;p.used=0;++p.index;
   }
  }catch(error){this.fail(error);}
 }
}
module.exports={Upload};
