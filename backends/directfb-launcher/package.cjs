#!/usr/bin/env node
'use strict';
const assert=require('node:assert/strict');const fs=require('node:fs');const path=require('node:path');const crypto=require('node:crypto');
const {validatePlan}=require('./trial.cjs');
const ROOT=path.resolve(__dirname,'../..');const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
function json(file){try{return JSON.parse(fs.readFileSync(file,'utf8'));}catch{throw Error('Invalid packaging JSON: '+path.basename(file));}}
function packageRuntime(build,baselineFile,output,target,nodeFile=null){
 build=path.resolve(build);output=path.resolve(output);
 assert.ok(output.startsWith(path.join(ROOT,'firmware')+path.sep)&&!fs.existsSync(output),'fresh private output required');
 assert.match(target,/^\/(?:tmp|dev\/shm)\/alvidaa-directfb-[a-f0-9]{12}$/);
 const manifest=json(path.join(build,'manifest.json')),old=json(baselineFile);
 assert.equal(manifest.status,'cross-built-not-TV-tested');assert.ok(manifest.launcher);
 for(const [file,expected] of Object.entries(manifest.inputs))assert.equal(hash(fs.readFileSync(file)),expected,'build input changed since compilation');
 for(const entry of ['./cli.cjs','./verify_package.cjs','./summarize.cjs'])require(entry);
 const seen=new Set();
 function visit(module){if(!module||seen.has(module.filename)||!module.filename.startsWith(ROOT+path.sep))return;seen.add(module.filename);for(const child of module.children)visit(child);}
 for(const entry of ['./cli.cjs','./verify_package.cjs','./summarize.cjs'])visit(require.cache[require.resolve(entry)]);const modules=[...seen].sort();
 const files=[];
 function add(source,relative,expected,mode){const data=fs.readFileSync(source);assert.equal(hash(data),expected);files.push({source,relative,sha256:expected,bytes:data.length,mode});}
 add(path.join(build,'alvidaa-directfb-launcher'),'bin/alvidaa-directfb-launcher',manifest.sha256,0o500);
 add(path.join(build,'loader-exec'),'bin/loader-exec',manifest.launcher.sha256,0o500);
 for(const file of modules)add(file,path.relative(ROOT,file),hash(fs.readFileSync(file)),0o400);
 const nativePins=old.assets.filter(a=>/^\/(lib|usr\/local|vendor|mslib|basic)\//.test(a.path));
 assert.ok(nativePins.length>0);const node=old.assets.find(a=>a.path===old.binaries.phoenix);assert.ok(node,'cached Node executable pin required');
 if(nodeFile)add(nodeFile,'bin/phoenix',node.sha256,0o500);
 const plan={format:'alvidaa-directfb-launcher-v1',profile:'55A7KAU-P1015-layer1',durationMs:0,stopTimeoutMs:10000,
  evidence:'OFFLINE DRAFT: cached native pins, not a current TV readiness result',
  program:target+'/bin/alvidaa-directfb-launcher',launcher:target+'/bin/loader-exec',phoenix:nodeFile?target+'/bin/phoenix':'/opt/pkgs/tv.vidaa.app.phoenix/bin/phoenix',
  libDirs:['/lib','/usr/local/lib','/basic/lib','/vendor/lib/directfb','/mslib','/vendor/lib'],expected:old.expected,
  assets:[...nativePins,...(nodeFile?[]:[{path:'/opt/pkgs/tv.vidaa.app.phoenix/bin/phoenix',sha256:node.sha256}]),...files.map(f=>({path:target+'/'+f.relative,sha256:f.sha256}))]};
 validatePlan(plan);fs.mkdirSync(output,{recursive:true,mode:0o700});
 for(const file of files){const dest=path.join(output,'payload',file.relative);fs.mkdirSync(path.dirname(dest),{recursive:true,mode:0o700});fs.copyFileSync(file.source,dest,fs.constants.COPYFILE_EXCL);fs.chmodSync(dest,file.mode);assert.equal(hash(fs.readFileSync(dest)),file.sha256);}
 fs.writeFileSync(path.join(output,'plan.json'),JSON.stringify(plan,null,2)+'\n',{flag:'wx',mode:0o600});
 const receipt={format:'alvidaa-directfb-package-v1',target,state:'offline-only-not-deployed',nativeBaselineSHA256:hash(fs.readFileSync(baselineFile)),planSHA256:hash(fs.readFileSync(path.join(output,'plan.json'))),files:files.map(({relative,sha256,bytes,mode})=>({relative,sha256,bytes,mode})),totalBytes:files.reduce((n,f)=>n+f.bytes,0)};
 fs.writeFileSync(path.join(output,'manifest.json'),JSON.stringify(receipt,null,2)+'\n',{flag:'wx',mode:0o600});
 return receipt;
}
if(require.main===module){try{assert.ok([6,7].includes(process.argv.length),'package.cjs BUILD CACHED_BASELINE OUTPUT TV_TMP_ROOT [CACHED_PHOENIX]');const result=packageRuntime(...process.argv.slice(2));console.log(JSON.stringify({state:result.state,files:result.files.length,totalBytes:result.totalBytes}));}catch(error){console.error(error.message);process.exitCode=1;}}
module.exports={packageRuntime};
