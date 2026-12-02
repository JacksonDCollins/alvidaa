'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const {snapshot,NativeCatalog}=require('./native_catalog.cjs');
const fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const tile=(id,name='Netflix')=>({id:356,appInfo:{unifiedAppName:id,url:'https://private.invalid/?token=SECRET'},showInfo:{title:name}});
const input=()=>({cloud:{columns:[{tiles:[tile('1')]}]},installed:{AppInfo:[]},backup:{storeApps:[]}});
test('publication remains readable with a restrictive supervisor umask',t=>{
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'native-catalog-test-'));fs.chmodSync(dir,0o700);
 const fixture=path.join(dir,'cloud.json');fs.writeFileSync(fixture,JSON.stringify(input().cloud),{mode:0o600});
 const open=fs.openSync,fstat=fs.fstatSync,vendor=new Set();
 const mask=process.umask(0o077);
 try{
  t.mock.method(fs,'openSync',(name,flags,mode)=>{
   if(String(name).startsWith('/APPS/')){if(!String(name).endsWith('/AllAppsData'))throw Object.assign(Error('absent'),{code:'ENOENT'});const fd=open(fixture,flags);vendor.add(fd);return fd;}
   const fd=open(name,flags,mode);vendor.delete(fd);return fd;
  });
  t.mock.method(fs,'fstatSync',fd=>{const s=fstat(fd);if(vendor.has(fd)){s.uid=311;s.gid=311;}return s;});
  const publisher=new NativeCatalog(dir,{apps:[],inputs:[]});assert.equal(publisher.refresh(),true);
  assert.equal(fs.statSync(path.join(dir,'catalog.json')).mode&0o777,0o444);
  assert.equal(JSON.parse(fs.readFileSync(path.join(dir,'catalog.json'),'utf8')).apps[0].id,'1');
  assert.equal(publisher.refresh(),true);
 }finally{process.umask(mask);t.mock.restoreAll();fs.rmSync(dir,{recursive:true,force:true});}
});
test('runtime IDs come from appInfo, not cloud tile IDs; URLs never leave metadata adapter',()=>{
 const json=snapshot(input()),v=JSON.parse(json);assert.equal(v.apps[0].id,'1');assert.equal(v.snapshot,true);assert.ok(!json.includes('SECRET'));assert.ok(!json.includes('url'));
});
test('installed rows override cached cloud rows; empty installed list does not resurrect backup apps',()=>{
 const x=input();x.installed.AppInfo=[{Id:'1',Title:'Installed name'},{Id:'42',Title:'Plex'}];x.backup.storeApps=[{Id:'99',Title:'Removed app'}];
 assert.deepEqual(JSON.parse(snapshot(x)).apps.map(a=>[a.id,a.name]),[['1','Installed name'],['42','Plex']]);
 x.installed={};assert.ok(JSON.parse(snapshot(x)).apps.some(a=>a.id==='99'));
});
test('lock map presence is conservative and launch metadata is not copied',()=>{
 const x=input();x.locked={'1':false};assert.equal(JSON.parse(snapshot(x)).apps[0].locked,true);
 x.locked={};x.hotel={'1':true};assert.equal(JSON.parse(snapshot(x)).apps[0].locked,true);
});
test('home is excluded; existing packaged artwork is retained by identity',()=>{
 const x=input();x.cloud.columns[0].tiles.push(tile('206','Home'));x.installed.AppInfo.push({Id:'vidaa-home',Title:'Native home'});
 const v=JSON.parse(snapshot(x,{apps:[{id:'1',iconKey:'icon_import_abc'}],inputs:[]}));assert.equal(v.apps.length,1);assert.equal(v.apps[0].iconKey,'icon_import_abc');
});
test('decoded artwork decorates existing identities without adding apps or authority',()=>{
 const x=input();x.locked={'1':true};const key='photo_'+'a'.repeat(64);
 const icons=new Map([['1',key],['999',key]]);
 const v=JSON.parse(snapshot(x,{apps:[],inputs:[]},icons));
 assert.equal(v.apps.length,1);assert.equal(v.apps[0].iconKey,key);assert.equal(v.apps[0].locked,true);assert.equal(v.snapshot,true);
 assert.throws(()=>snapshot(x,undefined,new Map([['1','../outside']])));
 assert.throws(()=>snapshot(x,undefined,new Map([['1','https://private.invalid/icon']])));
});
test('duplicate IDs, invalid text and oversized lists fail closed',()=>{
 const x=input();x.cloud.columns[0].tiles.push(tile('1'));assert.throws(()=>snapshot(x));
 x.cloud.columns[0].tiles=[tile('__proto__')];assert.throws(()=>snapshot(x));
 x.cloud.columns[0].tiles=[tile('1','bad\u0000name')];assert.throws(()=>snapshot(x));
 x.cloud.columns[0].tiles=Array.from({length:129},(_,i)=>tile(String(i+1)));assert.throws(()=>snapshot(x));
});
