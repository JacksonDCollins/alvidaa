#!/usr/bin/env node
'use strict';
const assert=require('node:assert/strict');
const fs=require('node:fs');
const os=require('node:os');
const path=require('node:path');
const {TVEmulator}=require('./tv.cjs');
async function until(check){const started=Date.now();while(!check()){assert.ok(Date.now()-started<5000,'demo timed out');await new Promise(resolve=>setTimeout(resolve,20));}}
async function main(){
 const output=fs.mkdtempSync(path.join(os.tmpdir(),'alvidaa-tv-demo-'));
 const tv=new TVEmulator();
 try {
  tv.start();await until(()=>tv.frames===1);fs.copyFileSync(tv.image,path.join(output,'launcher-before.bmp'));
  tv.key('select');await until(()=>tv.phase==='native');assert.equal(tv.display,null);assert.equal(tv.owner,'42');
  tv.returnFromApp();await until(()=>tv.phase==='launcher'&&tv.generation===2&&tv.frames===2);
  assert.equal(tv.app,null);assert.equal(tv.owner,'launcher');assert.equal(tv.selected,0);
  fs.copyFileSync(tv.image,path.join(output,'launcher-returned.bmp'));
  fs.writeFileSync(path.join(output,'trace.json'),JSON.stringify(tv.snapshot(),null,2)+'\n',{mode:0o600});
  console.log(JSON.stringify({result:'passed',simulated:true,displayCycles:2,appLaunches:tv.launches,outputDirectory:output}));
 }finally{await tv.close();}
}
if(require.main===module)main().catch(error=>{console.error(error);process.exitCode=1;});
module.exports={main};
