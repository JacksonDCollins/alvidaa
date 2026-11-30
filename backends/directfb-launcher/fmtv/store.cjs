'use strict';
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {preferences}=require('./controller.cjs');
function privateDirectory(directory){
 fs.mkdirSync(directory,{recursive:true,mode:0o700});
 const st=fs.lstatSync(directory);
 if(!st.isDirectory()||st.isSymbolicLink()||st.uid!==process.getuid()||(st.mode&0o077))throw new Error('State directory must be private and owned');
 return path.resolve(directory);
}
function atomic(file,bytes){
 const tmp=path.join(path.dirname(file),'.fmtv-'+crypto.randomBytes(12).toString('hex'));
 let fd;
 try{fd=fs.openSync(tmp,fs.constants.O_WRONLY|fs.constants.O_CREAT|fs.constants.O_EXCL|fs.constants.O_NOFOLLOW,0o600);fs.writeFileSync(fd,bytes);fs.fsyncSync(fd);fs.closeSync(fd);fd=undefined;fs.renameSync(tmp,file);}
 finally{if(fd!==undefined)fs.closeSync(fd);fs.rmSync(tmp,{force:true});}
}
function readPrivate(file,maximum=32768){
  let fd;
  try{fd=fs.openSync(file,fs.constants.O_RDONLY|fs.constants.O_NOFOLLOW|fs.constants.O_NONBLOCK);}
  catch(error){if(error.code==='ENOENT')return null;throw error;}
  try{
   const st=fs.fstatSync(fd);if(!st.isFile()||st.uid!==process.getuid()||st.nlink!==1||(st.mode&0o077)||st.size>maximum)throw new Error('Unsafe preference file');
   const b=Buffer.alloc(st.size+1);let used=0,n;
   while(used<b.length&&(n=fs.readSync(fd,b,used,b.length-used,used)))used+=n;
   if(used!==st.size)throw new Error('Preferences changed during read');
   const text=b.subarray(0,used).toString('utf8');if(!Buffer.from(text,'utf8').equals(b.subarray(0,used)))throw new Error('Invalid state encoding');
   return text;
  }finally{fs.closeSync(fd);}
}
class PreferenceStore {
 constructor(directory){this.directory=privateDirectory(directory);this.file=path.join(this.directory,'fmtv-preferences.json');this.last=undefined;}
 read(){return readPrivate(this.file);}
 load(){
  const raw=this.read();let parsed={version:1,prefs:{}};
  if(raw!==null){try{parsed=JSON.parse(raw);}catch{throw new Error('Corrupt preferences; existing file preserved');}}
  if(parsed?.version!==1)throw new Error('Unknown preference version');
  const prefs=preferences(parsed.prefs);this.last=raw;return prefs;
 }
 save(value){
  const prefs=preferences(value);if(this.last===undefined)this.load();
  const lock=path.join(this.directory,'.preferences.lock');
  const fd=fs.openSync(lock,fs.constants.O_WRONLY|fs.constants.O_CREAT|fs.constants.O_EXCL|fs.constants.O_NOFOLLOW,0o600);
  try{
   if(this.read()!==this.last)throw new Error('Preferences changed by another writer');
   const bytes=JSON.stringify({version:1,prefs})+'\n';atomic(this.file,bytes);this.last=bytes;
  }finally{fs.closeSync(fd);fs.unlinkSync(lock);}
 }
}
module.exports={PreferenceStore,privateDirectory,atomic,readPrivate};
