'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {sweepStale}=require('./restore-stock.cjs');
const me=process.getuid();
function world({files={'replacement':'x','startgui.sh':'x','restore.cjs':'x','child.json':'{"pid":7,"start":"70","exe":"/replacement"}','watchdog.json':'{"ok":true}','restart.claim':'claimed\n'},mountinfo='',uptime='1000.5 0\n'}={}){
 const base=fs.mkdtempSync(path.join(os.tmpdir(),'sweep-')),root=base+'/shm',proc=base+'/proc',stage=root+'/alvidaa-replacement-AbC123';
 fs.mkdirSync(root);fs.mkdirSync(proc+'/self',{recursive:true});fs.mkdirSync(stage,{mode:0o711});
 fs.writeFileSync(proc+'/uptime',uptime);fs.writeFileSync(proc+'/self/mountinfo',mountinfo);
 for(const [name,body] of Object.entries(files))fs.writeFileSync(stage+'/'+name,body);
 const receipts=[];
 return {root,proc,stage,receipts,run:(ownerUid=me)=>{sweepStale({emit:x=>receipts.push(x),root,proc,ownerUid});return receipts;}};
}
function process_(w,pid,{exe='/usr/bin/x',cwd='/',fd=[],cmdline='x',start='1'}={}){
 const d=w.proc+'/'+pid;fs.mkdirSync(d+'/fd',{recursive:true});
 fs.symlinkSync(exe,d+'/exe');fs.symlinkSync(cwd,d+'/cwd');fd.forEach((t,i)=>fs.symlinkSync(t,d+'/fd/'+i));
 fs.writeFileSync(d+'/cmdline',cmdline);fs.writeFileSync(d+'/stat',pid+' (x) S '+Array(18).fill('0').join(' ')+' '+start);
}
const kept=(w,reason)=>{const [r]=w.receipts;assert.equal(r.removed,false);assert.match(r.reason,reason);assert.ok(fs.existsSync(w.stage));};

test('finished leftover is removed and its watchdog result reported',()=>{
 const w=world();process_(w,5);
 const [r]=w.run();
 assert.equal(w.receipts.length,1);assert.equal(r.stage,'stale-stage');assert.equal(r.removed,true);assert.deepEqual(r.watchdog,{ok:true});
 assert.equal(r.path,w.stage);assert.equal(fs.existsSync(w.stage),false);
});
test('expired guard lease does not block removal, fresh one does',()=>{
 const old=world({files:{'guard.lease':'900\n','guard.ready':'READY\n'}});assert.equal(old.run()[0].removed,true);
 const fresh=world({files:{'guard.lease':'990\n'}});fresh.run();kept(fresh,/lease/);
});
test('nothing to remove emits nothing and ignores other names',()=>{
 const w=world();fs.renameSync(w.stage,w.root+'/other');fs.mkdirSync(w.root+'/alvidaa-replacement-short');
 assert.deepEqual(w.run(),[]);assert.ok(fs.existsSync(w.root+'/other'));
});
test('unexpected entry leaves the directory alone and still reports the result',()=>{
 const w=world();fs.mkdirSync(w.stage+'/ui');w.run();kept(w,/unexpected entry: ui/);assert.deepEqual(w.receipts[0].watchdog,{ok:true});
});
test('symlink entry is not followed or removed',()=>{
 const w=world();fs.rmSync(w.stage+'/restart.claim');fs.writeFileSync(w.root+'/victim','v');fs.symlinkSync(w.root+'/victim',w.stage+'/restart.claim');
 w.run();kept(w,/not a regular/);assert.ok(fs.existsSync(w.root+'/victim'));
});
test('symlinked stage directory is not removed',()=>{
 const w=world();fs.renameSync(w.stage,w.root+'/real');fs.symlinkSync(w.root+'/real',w.stage);
 w.run();assert.match(w.receipts[0].reason,/not a real directory/);assert.ok(fs.existsSync(w.root+'/real/replacement'));
});
test('non-root owner is left alone',()=>{
 const w=world();w.run(me+1);kept(w,/not owned by root/);
});
test('mount from or onto the stage is left alone',()=>{
 for(const line of ['1 0 0:1 /alvidaa-replacement-AbC123/startgui.sh /opt/x rw - tmpfs t rw','1 0 0:1 / ROOT/alvidaa-replacement-AbC123/ui rw - tmpfs t rw']){
  const w=world();fs.writeFileSync(w.proc+'/self/mountinfo',line.replace('ROOT',w.root));w.run();kept(w,/mounted/);
 }
});
test('a process with exe, cwd, open file or command line inside the stage is left alone',()=>{
 for(const where of ['exe','cwd','fd','cmdline']){
  const w=world(),inside=w.stage+'/replacement';
  process_(w,9,where==='exe'?{exe:inside}:where==='cwd'?{cwd:w.stage}:where==='fd'?{fd:[inside+' (deleted)']}:{cmdline:'sh\0'+w.stage+'/restore.cjs'});
  w.run();kept(w,/in use by process 9/);
 }
});
test('a recorded child with matching identity is left alone, a reused pid is not',()=>{
 const live=world();process_(live,7,{exe:'/replacement',start:'70'});live.run();kept(live,/recorded process still running/);
 const reused=world();process_(reused,7,{exe:'/replacement',start:'71'});assert.equal(reused.run()[0].removed,true);
});
test('unreadable child record fails closed',()=>{
 const w=world({files:{'child.json':'{'}});w.run();kept(w,/JSON|Unexpected|position/);
});
