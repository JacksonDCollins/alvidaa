'use strict';
const {test,before,after}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {spawn}=require('node:child_process');
const {setTimeout:delay}=require('node:timers/promises');
const {build}=require('./emulator/build.cjs');
const {prepareAssets}=require('./fmtv/assets.cjs');
const {Controller}=require('./fmtv/controller.cjs');
const {createLocale}=require('./fmtv/locale.cjs');
const {cardinal}=require('./fmtv/locale-native.cjs');
const {layout,encode}=require('./fmtv/scene.cjs');
const {PreferenceStore}=require('./fmtv/store.cjs');
const {TVEmulator}=require('./emulator/tv.cjs');
const {NativeUI}=require('./native_ui_service.cjs');
let directory,assets,binary,tables;
before(()=>{directory=fs.mkdtempSync(path.join(os.tmpdir(),'fmtv-native-test-'));binary=build(directory,{fmtv:true});assets=prepareAssets(path.join(directory,'assets'));tables=JSON.parse(fs.readFileSync(path.join(assets,'locales.json'),'utf8'));});
after(()=>fs.rmSync(directory,{recursive:true,force:true}));
async function wait(predicate){for(let i=0;i<200;i++){if(predicate())return;await delay(25);}throw new Error('native UI wait timed out');}
async function render(bytes){
 const file=path.join(directory,'frame.scene');fs.writeFileSync(file,bytes);const image=path.join(directory,'frame.bmp');
 const child=spawn(binary,[image,'0','none','HOST-EMULATOR-ONLY',assets,file]);let output='',errors='';
 child.stdout.on('data',data=>{output+=data;if(output.includes('"event":"frame"')&&!child.stdin.writableEnded)child.stdin.end('stop\n');});
 child.stderr.on('data',data=>{errors+=data;});const timer=setTimeout(()=>child.kill('SIGKILL'),5000);
 const code=await new Promise((resolve,reject)=>{child.on('error',reject);child.on('exit',resolve);});clearTimeout(timer);
 return {code,rows:output.trim().split('\n').filter(Boolean).map(s=>JSON.parse(s)),errors,image};
}
test('unscaled opaque blit matches the interpolation path at the surface edge',async()=>{
 const image=Buffer.alloc(28);image.write('FRA1');image.writeUInt32LE(2,4);image.writeUInt32LE(2,8);
 for(let i=0;i<4;i++)image.writeUInt32LE([0xff123456,0xffabcdef,0xff102030,0xff405060][i],12+i*4);
 const file=path.join(assets,'opaque_fast.rgba');
 for(const alpha of [255,128]){
  image[27]=alpha;fs.writeFileSync(file,image);
  const command={op:3,x:1918,y:1078,w:2,h:2,color:0,size:0,text:'opaque_fast'};
  let result=await render(encode([command]));assert.equal(result.code,0,result.errors);const actual=fs.readFileSync(result.image);
  result=await render(encode([{...command,size:256}]));assert.equal(result.code,0,result.errors);
  assert.deepEqual(actual,fs.readFileSync(result.image));
 }
});
test('implemented native animation, gradients and alignment render together',async()=>{
 const photo=Buffer.alloc(28);photo.write('FRA1');photo.writeUInt32LE(2,4);photo.writeUInt32LE(2,8);
 for(let i=0;i<4;i++)photo.writeUInt32LE(i%2?0xff2080e0:0xffe08020,12+i*4);
 fs.writeFileSync(path.join(directory,'photo_demo.rgba'),photo);
 const ui=new Controller({apps:[{id:'42',title:'Plex'}]});ui.saver=true;ui.saverAt=0;
 ui.saverPhotos=[{imageKey:'photo_demo',title:'Demo',appId:'42'}];
 const frame=layout(ui,13200);assert.equal(frame.commands.filter(c=>c.op===5).length,2);
 frame.commands.push({op:6,x:100,y:100,w:400,h:80,color:0xffffffff,size:40,text:'Centered'},
  {op:7,x:100,y:200,w:400,h:80,color:0xffffffff,size:40,text:'Right aligned'});
 const result=await render(encode(frame.commands));assert.equal(result.code,0,result.errors);assert.equal(result.rows[0].missingGlyphs,0);
});
test('native renderer draws every settings catalogue with no missing glyphs',async()=>{
 const locale=createLocale({tables});const ui=new Controller({locale,apps:[{id:'42',title:'Plex'}]});
 for(const language of locale.languages()){
  ui.update({language:language.code,theme:'light'});ui.open('settings');
  const result=await render(encode(layout(ui,Date.UTC(2026,0,17,12,30)).commands));
  assert.equal(result.code,0,language.code+result.errors);assert.equal(result.rows[0].missingGlyphs,0,language.code);
  assert.equal(result.rows.at(-1).cleanup,true);assert.equal(result.rows.at(-1).liveResources,0);
  const bmp=fs.readFileSync(result.image);assert.equal(bmp.subarray(0,2).toString(),'BM');assert.equal(bmp.length,54+1920*1080*3);
 }
});
test('all native UI panels render, including empty grid and moving saver',async()=>{
 const ui=new Controller({locale:createLocale({tables}),apps:[{id:'42',title:'Plex'}]});
 for(const zone of ['shelf','top','drawer','apps','settings','edit','language']){
  ui.open(zone);const result=await render(encode(layout(ui).commands));assert.equal(result.code,0,zone+result.errors);
 }
 ui.saver=true;const result=await render(encode(layout(ui).commands));assert.equal(result.code,0);
});
test('native scene rejects malformed packets and excessive work, releasing the window',async()=>{
 const valid=encode([{op:1,x:0,y:0,w:1920,h:1080,color:0xff000000}]);
 const unknown=Buffer.from(valid);unknown.writeUInt32LE(99,16);
 const outside=Buffer.from(valid);outside.writeUInt32LE(1921,28);
 const invalidText=encode([{op:2,x:0,y:0,w:200,h:100,color:0xffffffff,size:30,text:'ab'}]);invalidText[48]=0xc0;
 const costly=encode(Array.from({length:30},()=>({op:1,x:0,y:0,w:1920,h:1080,color:0xffffffff})));
 for(const bytes of [valid.subarray(0,15),unknown,outside,invalidText,costly,Buffer.concat([valid,Buffer.from([0])])]){
  const r=await render(bytes);assert.equal(r.code,126);assert.equal(r.rows.at(-1).liveResources,0);assert.equal(r.rows.at(-1).cleanup,true);
 }
});
test('native locale adapter matches ICU cardinal categories and localized dates',()=>{
 for(const language of createLocale().languages()){
  const native=createLocale({tables,language:language.code}),host=createLocale({language:language.code}),rule=new Intl.PluralRules(host.locale);
  for(const n of [...Array.from({length:1000},(_,i)=>i),...Array.from({length:1000},(_,i)=>i/10),1e6,2e6,1e6+.5])assert.equal(cardinal(host.locale,n),rule.select(n),host.locale+':'+n);
  assert.equal(native.date('format|EEEE, MMMM d',Date.UTC(2026,0,17,12)),host.date('format|EEEE, MMMM d',Date.UTC(2026,0,17,12)),host.locale);
 }
});
test('preferences survive restart and concurrent stale writers cannot overwrite them',()=>{
 const dir=path.join(directory,'prefs'),a=new PreferenceStore(dir),b=new PreferenceStore(dir);a.load();b.load();
 a.save({language:'de',theme:'dark',shelf:['42'],unrelated:'keep'});
 assert.throws(()=>b.save({theme:'light'}),/another writer/);
 assert.equal(new PreferenceStore(dir).load().language,'de');assert.equal(new PreferenceStore(dir).load().unrelated,'keep');
 assert.equal(fs.statSync(a.file).mode&0o777,0o600);
 fs.writeFileSync(a.file,'not json');assert.throws(()=>new PreferenceStore(dir).load(),/Corrupt/);assert.equal(fs.readFileSync(a.file,'utf8'),'not json');
});
test('preferences reject symlinks and insecure files without touching their targets',()=>{
 const store=new PreferenceStore(path.join(directory,'unsafe')),target=path.join(directory,'untouched');fs.writeFileSync(target,'unchanged');fs.symlinkSync(target,store.file);
 assert.throws(()=>store.load());assert.equal(fs.readFileSync(target,'utf8'),'unchanged');fs.unlinkSync(store.file);
 fs.writeFileSync(store.file,'{"version":1,"prefs":{}}',{mode:0o644});assert.throws(()=>store.load(),/Unsafe/);
});
test('native UI preserves selected app across two shared-controller round trips',async()=>{
 const tv=new TVEmulator({fmtv:true,binary,assets});
 try{
  tv.start();await wait(()=>tv.phase==='launcher'&&tv.displayReady);
  tv.key('down');await wait(()=>tv.frames>=2);assert.equal(tv.snapshot().ui.zone,'drawer');tv.key('back');await wait(()=>tv.frames>=3);
  for(let cycle=0;cycle<2;cycle++){
   tv.key('select');await wait(()=>tv.phase==='native');assert.equal(tv.display,null);assert.equal(tv.ui.active,false);
   tv.returnFromApp();await wait(()=>tv.phase==='launcher'&&tv.displayReady);assert.equal(tv.snapshot().ui.shelf[tv.snapshot().ui.index].id,'42');
  }
  assert.equal(tv.launches,2);assert.ok(tv.log.filter(r=>r.event==='display-released').every(r=>r.clean));
 }finally{await tv.close();}
});
test('screensaver movement and a full drawer always stay in the viewport',()=>{
 const ui=new Controller({inputs:Array.from({length:128},(_,i)=>({id:String(i),title:'Input '+i}))});
 ui.saver=true;for(let minute=0;minute<60;minute++)assert.doesNotThrow(()=>encode(layout(ui,new Date(2026,0,17,12,minute).getTime()).commands));
 ui.saver=false;ui.open('drawer');for(let i=0;i<ui.items().length;i++){ui.index=i;assert.doesNotThrow(()=>encode(layout(ui).commands));}
});
test('native picture cache is separate from immutable fonts and carries real pixels',async()=>{
 const bytes=Buffer.alloc(16);bytes.write('FRA1');bytes.writeUInt32LE(1,4);bytes.writeUInt32LE(1,8);bytes.writeUInt32LE(0xff336699,12);
 fs.writeFileSync(path.join(directory,'photo_test.rgba'),bytes,{mode:0o600});
 const result=await render(encode([{op:3,x:0,y:0,w:1,h:1,color:0,text:'photo_test'}],77));
 assert.equal(result.code,0);assert.equal(result.rows[0].uiRevision,77);
 const bmp=fs.readFileSync(result.image),topRow=54+(bmp.readUInt32LE(22)-1)*bmp.readUInt32LE(18)*3;
 assert.deepEqual([...bmp.subarray(topRow,topRow+3)],[0x99,0x66,0x33]);
});
test('pointer input is rejected until the native frame acknowledges the current scene',async()=>{
 const tv=new TVEmulator({fmtv:true,binary,assets});
 try{tv.start();await wait(()=>tv.displayReady);tv.ui.controller.open('settings');tv.ui.paint();
  assert.throws(()=>tv.pointer(620,280),/unavailable/);
  await wait(()=>tv.presentedRevision===tv.ui.revision);assert.equal(tv.pointer(620,280),true);
 }finally{await tv.close();}
});
test('immutable assets are verified before starting the firmware UI worker',()=>{
 const {verifyAssets}=require('./fmtv/asset-check.cjs');assert.equal(verifyAssets(assets).version,1);
 const file=path.join(assets,'fonts.list'),original=fs.readFileSync(file);
 try{fs.writeFileSync(file,'changed');assert.throws(()=>verifyAssets(assets),/integrity mismatch/);}
 finally{fs.writeFileSync(file,original);}
});
test('public artwork forces a redraw and an interrupted download is cancelled on pause',async()=>{
 const {Runtime}=require('./fmtv/runtime.cjs');const dir=path.join(directory,'images');fs.mkdirSync(dir,{mode:0o700});
 const png=fs.readFileSync(path.join(__dirname,'../../tools/launcher-host/third-party/free-my-tv/upstream/symbols/settings.png'));
 const ui=new Runtime({directory:dir,assets,downloadImage:async()=>png});
 try{ui.resume();const revision=ui.revision;await ui.images(['https://image.tmdb.org/t/p/w1280/test.jpg']);
  assert.ok(ui.revision>revision);assert.equal(fs.readdirSync(dir).filter(n=>n.endsWith('.rgba')).length,2);
  ui.downloadImage=(_url,signal)=>new Promise((_resolve,reject)=>signal.addEventListener('abort',()=>reject(new Error('cancelled')),{once:true}));
  ui.pending=ui.images(['https://image.tmdb.org/t/p/w1280/cancel.jpg']);await delay(10);
  const start=Date.now();await ui.close();assert.ok(Date.now()-start<1000);
 }finally{await ui.close();}
});
test('broker accepts an owned OK token after its matching release, once only',async()=>{
 const dir=path.join(directory,'worker');fs.mkdirSync(dir,{mode:0o700});const commands=[];
 const ui=new NativeUI(line=>commands.push(line),{directory:dir,assets,apps:[{id:'42',title:'Plex'}]});
 try{
  await ui.start();ui.handle({stage:'session',action:'phase',generation:1,detail:'launcher'});
  ui.handle({stage:'ui-key',generation:1,sequence:1,key:4,down:1});ui.handle({stage:'ui-key',generation:1,sequence:2,key:4,down:0});
  await wait(()=>commands.some(c=>c==='ui-select 1 1 42\n'));
  ui.handle({stage:'ui-key',generation:1,sequence:1,key:4,down:1});await delay(50);
  assert.equal(commands.filter(c=>c.startsWith('ui-select')).length,1);
 }finally{await ui.close();}
});
