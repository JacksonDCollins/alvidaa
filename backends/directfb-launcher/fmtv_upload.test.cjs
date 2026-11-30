'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path'),crypto=require('node:crypto');
const {Upload}=require('./fmtv/upload.cjs');
const record=(name,bytes)=>({name,bytes:bytes.length,sha256:crypto.createHash('sha256').update(bytes).digest('hex'),mode:0o440});
test('RAM package upload is bounded, hashed and immutable before completion',async()=>{
 const parent=fs.mkdtempSync(path.join(os.tmpdir(),'fmtv-upload-')),root=path.join(parent,'ui'),u=new Upload(),bytes=Buffer.from('verified bytes');
 const mask=process.umask(0o077);
 try{const done=u.begin(root,[record('assets/example',bytes)]);u.accept({type:'file',index:0,offset:0,data:bytes.subarray(0,3).toString('base64')});u.accept({type:'file',index:0,offset:3,data:bytes.subarray(3).toString('base64')});u.accept({type:'end'});await done;
  assert.deepEqual(fs.readFileSync(path.join(root,'assets/example')),bytes);assert.equal(fs.statSync(path.join(root,'assets/example')).mode&0o777,0o440);
  assert.equal(fs.statSync(root).mode&0o777,0o750);assert.equal(fs.statSync(path.join(root,'assets')).mode&0o777,0o750);
  assert.throws(()=>u.begin(root,[record('assets/example',bytes)]),/EEXIST/);
 }finally{process.umask(mask);fs.rmSync(parent,{recursive:true,force:true});}
});
test('timeout reports bounded byte/file progress without paths and retains the 30s deadline',async t=>{
 const callbacks=[];
 t.mock.method(global,'setTimeout',(callback,ms)=>{assert.equal(ms,30000);callbacks.push(callback);return 1;});
 t.mock.method(global,'clearTimeout',()=>{});
 const parent=fs.mkdtempSync(path.join(os.tmpdir(),'fmtv-upload-timeout-'));
 try{
  for(const mode of [0,1,2]){
   const u=new Upload(),a=Buffer.from('abcd'),b=Buffer.from('efghi');
   const done=u.begin(path.join(parent,String(mode)),[record('assets/private-a',a),record('assets/private-b',b)]);
   const expected=mode===0?'files=0/2, bytes=0/9':mode===1?'files=1/2, bytes=6/9':'files=2/2, bytes=9/9';
   const rejected=assert.rejects(done,error=>{assert.equal(error.message,`UI upload timed out (${expected})`);return true;});
   if(mode){u.accept({type:'file',index:0,offset:0,data:a.toString('base64')});u.accept({type:'file',index:1,offset:0,data:(mode===1?b.subarray(0,2):b).toString('base64')});}
   const fd=u.pending.fd;callbacks.at(-1)();await rejected;
   assert.equal(u.pending,null);if(fd!==null)assert.throws(()=>fs.fstatSync(fd),{code:'EBADF'});
   callbacks.at(-1)(); // A late timer cannot resurrect or reject the upload twice.
  }
 }finally{fs.rmSync(parent,{recursive:true,force:true});}
});
test('upload refuses traversal, corruption, truncation and unexpected offsets',async()=>{
 const parent=fs.mkdtempSync(path.join(os.tmpdir(),'fmtv-upload-bad-')),bytes=Buffer.from('safe');
 try{
  for(const name of ['assets/../escape','/assets/x','server/keys/key','assets/./x'])assert.throws(()=>new Upload().begin(path.join(parent,'unused'),[record(name,bytes)]),/manifest/);
  for(const mode of ['corrupt','truncated','offset','disconnect']){
   const u=new Upload(),done=u.begin(path.join(parent,mode),[record('assets/x',bytes)]),rejected=assert.rejects(done);
   if(mode==='disconnect')u.end();else if(mode==='truncated')u.accept({type:'end'});else u.accept({type:'file',index:0,offset:mode==='offset'?1:0,data:Buffer.from('evil').toString('base64')});
   await rejected;assert.equal(u.pending,null);
  }
 }finally{fs.rmSync(parent,{recursive:true,force:true});}
});
