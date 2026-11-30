#!/usr/bin/env node
'use strict';
const assert=require('node:assert/strict');const fs=require('node:fs');const path=require('node:path');const crypto=require('node:crypto');
const {validatePlan}=require('./trial.cjs');const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
function readJSON(file){const data=fs.readFileSync(file);assert.ok(data.length<=1024*1024);try{return JSON.parse(data);}catch{throw Error('Invalid package JSON');}}
function verifyPackage(directory,expectedHash,deployed=false){
 directory=path.resolve(directory);assert.match(expectedHash,/^[a-f0-9]{64}$/);
 assert.equal(fs.realpathSync(directory),directory,'package root is aliased');
 const metadata=path.join(directory,'manifest.json');assert.equal(hash(fs.readFileSync(metadata)),expectedHash,'manifest changed');
 const m=readJSON(metadata);assert.equal(m.format,'alvidaa-directfb-package-v1');assert.ok(Array.isArray(m.files)&&m.files.length>0&&m.files.length<=128);
 if(deployed)assert.equal(directory,m.target,'wrong staged root');
 const payload=deployed?directory:path.join(directory,'payload');const wanted=new Set();let total=0;
 for(const row of m.files){
  assert.ok(typeof row.relative==='string'&&!path.isAbsolute(row.relative)&&path.normalize(row.relative)===row.relative&&!row.relative.split('/').includes('..')&&!/[\\\0]/.test(row.relative),'unsafe package path');
  assert.ok(!wanted.has(row.relative),'duplicate package path');wanted.add(row.relative);
  const file=path.join(payload,row.relative),s=fs.lstatSync(file);assert.ok(s.isFile()&&!s.isSymbolicLink()&&s.uid===process.getuid());
  assert.equal(fs.realpathSync(file),file,'aliased payload');assert.equal(s.mode&0o777,row.mode);assert.equal(s.size,row.bytes);assert.ok(s.size<=(row.relative==='bin/phoenix'?64:16)*1024*1024);
  assert.equal(hash(fs.readFileSync(file)),row.sha256,'payload changed');total+=s.size;
 }
 function walk(dir,relative=''){
  for(const name of fs.readdirSync(dir)){const rel=relative?relative+'/'+name:name;if(deployed&&!relative&&['manifest.json','plan.json'].includes(name))continue;
   const file=path.join(dir,name),s=fs.lstatSync(file);assert.ok(!s.isSymbolicLink(),'unknown symlink');
   if(s.isDirectory()){assert.ok(s.uid===process.getuid()&&!(s.mode&0o022));walk(file,rel);}else assert.ok(wanted.has(rel),'unknown staged file');
  }
 }
 walk(payload);assert.equal(total,m.totalBytes);
 const planFile=path.join(directory,'plan.json');assert.equal(hash(fs.readFileSync(planFile)),m.planSHA256,'plan changed');const plan=readJSON(planFile);const pins=validatePlan(plan);
 for(const row of m.files)assert.equal(pins.get(m.target+'/'+row.relative),row.sha256,'plan/payload mismatch');
 return {files:m.files.length,totalBytes:total,target:m.target,liveReadiness:false};
}
if(require.main===module){try{assert.ok(process.argv.length===4||(process.argv.length===5&&process.argv[4]==='--deployed'),'verify_package.cjs DIRECTORY MANIFEST_SHA256 [--deployed]');console.log(JSON.stringify(verifyPackage(process.argv[2],process.argv[3],process.argv.length===5)));}catch(error){console.error(error.message);process.exitCode=1;}}
module.exports={verifyPackage};
