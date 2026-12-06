'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm'),fs=require('node:fs'),crypto=require('node:crypto');
const source=fs.readFileSync(__dirname+'/restore-stock.cjs','utf8');
test('only the explicit two-cycle harness receives a longer bounded watchdog',()=>{
 const budget=require('./restore-stock.cjs').watchdogBudget;
 assert.equal(budget(2),165000);assert.equal(budget(2,true),210000);
 for(const value of [undefined,0,1,3,Infinity,'2'])assert.equal(budget(value),65000);
});
function fixture({foreign=false,gui=true,reused=false,launch=false,claimExists=false,ui=false,foreignUi=false}={}){
 let mounted=true;const calls=[];const ids={1:{pid:1,start:'11',exe:'/lower'},2:{pid:2,start:'22',exe:'/opt/hisenseUI/bin/hisenseUI'},3:{pid:3,start:reused?'99':'33',exe:'/replacement'}};
 if(ui)ids[4]={pid:4,start:'44',exe:'/phoenix'};
 if(!gui)delete ids[2];const child={pid:3,start:'33',exe:'/replacement'};
 const fake={
  readFileSync(path){
   if(path==='/child'||path==='/trial/child.json')return JSON.stringify(child);
   if(path==='/trial/ui-child.json')return JSON.stringify({pid:4,start:'44',exe:'/phoenix'});
   if(path==='/proc/self/mountinfo')return mounted?'1 0 0:1 / /target rw - tmpfs tmpfs rw':'';
   if(path==='/target')return 'original';
   if(path==='/usr/local/bin/secure_exec')return 'stock-exec';
   if(path==='/proc/sys/kernel/random/boot_id')return 'same-boot';
   const match=path.match(/^\/proc\/(\d+)\/(stat|status)$/);const id=match&&ids[match[1]];
   if(id)return match[2]==='status'?'Uid:\t311 311 311 311':'0 (test) S '+Array(18).fill('0').join(' ')+' '+id.start;
   const e=Error('missing');e.code='ENOENT';throw e;
  },
  readlinkSync(path){const m=path.match(/^\/proc\/(\d+)\/exe$/);if(m&&ids[m[1]])return ids[m[1]].exe;throw Error('missing');},
  statSync(path){return {dev:1,ino:foreign&&path==='/target'?9:2};},
  readdirSync(){return Object.keys(ids);},
  lstatSync(){return {isDirectory:()=>true,uid:foreignUi?311:0,mode:0o750};},
  rmSync(path,options){assert.equal(path,'/trial/ui');assert.equal(options.recursive,true);assert.equal(ids[4],undefined);calls.push(['remove-ui']);},
  writeFileSync(path,body,options){assert.equal(path,'/claim');assert.equal(options.flag,'wx');if(claimExists){const e=Error('claimed');e.code='EEXIST';throw e;}claimExists=true;}
 };
 const mod={exports:{}};const proc={argv:[],kill(pid,signal){calls.push(['kill',pid,signal]);assert.ok(pid===3||(ui&&pid===4));delete ids[pid];}};
 const cp={execFileSync(file,args){calls.push([file,args]);assert.equal(file,'/bin/umount');assert.deepEqual(Array.from(args),['/target']);mounted=false;}};
 cp.spawn=(file,args)=>{assert.equal(file,'/usr/local/bin/secure_exec');assert.deepEqual(Array.from(args),['hisenseUI','/target']);calls.push(['spawn',file]);ids[2]={pid:2,start:'44',exe:'/opt/hisenseUI/bin/hisenseUI'};return {on(){return this;},unref(){}};};
 const req=name=>({fs:fake,child_process:cp,crypto})[name];
 vm.runInNewContext(source,{require:req,module:mod,process:proc,setTimeout:fn=>fn(),setInterval(){throw Error('unexpected watchdog');}});
 const data={pidFile:'/child',target:'/target',override:'/override',originalHash:crypto.createHash('sha256').update('original').digest('hex'),lower:[ids[1]],bootId:'same-boot'};
 if(ui){data.pidFile='/trial/child.json';data.uiRoot='/trial/ui';data.uiPidFile='/trial/ui-child.json';}
 if(launch){data.restartClaim='/claim';data.secureExecHash=crypto.createHash('sha256').update('stock-exec').digest('hex');}
 return {run:()=>mod.exports(data),calls};
}
test('stops only owned replacement and performs ordinary unmount without reboot',async()=>{const f=fixture();const r=await f.run();assert.equal(r.ok,true);assert.equal(r.sameBoot,true);assert.equal(f.calls.length,2);});
test('PID reuse is not signalled',async()=>{const f=fixture({reused:true});assert.equal((await f.run()).ok,true);assert.equal(f.calls.length,1);});
test('unowned mount is not removed',async()=>{const f=fixture({foreign:true});assert.equal((await f.run()).ok,false);assert.equal(f.calls.filter(x=>x[0]==='/bin/umount').length,0);});
test('explicit stock launch runs once when supervisor does not restart it',async()=>{const f=fixture({gui:false,launch:true});const r=await f.run();assert.equal(r.ok,true);assert.equal(r.explicitStockLaunch,true);assert.equal(f.calls.filter(x=>x[0]==='spawn').length,1);});
test('existing restart claim is not stolen',async()=>{const f=fixture({gui:false,launch:true,claimExists:true});assert.equal((await f.run()).ok,false);assert.equal(f.calls.filter(x=>x[0]==='spawn').length,0);});
test('owned UI worker and RAM bundle are removed before stock is unmasked',async()=>{const f=fixture({ui:true});assert.equal((await f.run()).ok,true);assert.deepEqual(f.calls.map(x=>x[0]),['kill','kill','remove-ui','/bin/umount']);});
test('foreign UI directory ownership is refused',async()=>{const f=fixture({ui:true,foreignUi:true});assert.equal((await f.run()).ok,false);assert.ok(!f.calls.some(x=>x[0]==='remove-ui'));});
test('missing stock restart is reported without escalation',async()=>{const f=fixture({gui:false});const r=await f.run();assert.equal(r.ok,false);assert.match(r.error,/no reset attempted/);assert.equal(f.calls.length,2);});
