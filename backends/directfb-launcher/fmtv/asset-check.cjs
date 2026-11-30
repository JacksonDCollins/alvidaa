'use strict';
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
function verifyAssets(directory){
 const owner=process.getuid(),st=fs.lstatSync(directory);
 if(!st.isDirectory()||st.uid!==owner||(st.mode&0o022))throw new Error('Unsafe native assets directory');
 function read(name,limit){
  const fd=fs.openSync(path.join(directory,name),fs.constants.O_RDONLY|fs.constants.O_NOFOLLOW|fs.constants.O_NONBLOCK);
  try{
   const s=fs.fstatSync(fd);if(!s.isFile()||s.uid!==owner||s.nlink!==1||(s.mode&0o022)||s.size>limit)throw new Error('Unsafe native asset');
   const bytes=Buffer.alloc(s.size+1);let used=0,n;
   while(used<bytes.length&&(n=fs.readSync(fd,bytes,used,bytes.length-used,used)))used+=n;
   if(used!==s.size)throw new Error('Native asset changed while reading');return bytes.subarray(0,used);
  }finally{fs.closeSync(fd);}
 }
 let manifest;
 try{manifest=JSON.parse(read('assets.json',65536));}catch{throw new Error('Invalid native asset manifest');}
 if(!manifest||manifest.version!==1||manifest.revision!=='f2d984c51edca1544e39f2d44cdf86b75b0b6703'||!manifest.files||Object.keys(manifest.files).length>128)throw new Error('Invalid native asset manifest');
 for(const name of ['fonts.list','locales.json','image-asset'])if(!manifest.files[name])throw new Error('Incomplete native assets');
 let total=0;
 for(const [name,record] of Object.entries(manifest.files)){
  if(!/^[A-Za-z0-9_.-]{1,100}$/.test(name)||name==='.'||name==='..'||!Number.isSafeInteger(record?.bytes)||record.bytes<1||record.bytes>32*1024*1024)throw new Error('Invalid native asset entry');
  total+=record.bytes;if(total>64*1024*1024)throw new Error('Native asset budget exceeded');
  const bytes=read(name,record.bytes);
  if(bytes.length!==record.bytes||crypto.createHash('sha256').update(bytes).digest('hex')!==record.sha256)throw new Error('Native asset integrity mismatch');
 }
 return manifest;
}
module.exports={verifyAssets};
