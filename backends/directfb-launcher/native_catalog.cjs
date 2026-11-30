'use strict';
// Supervisor-side metadata only: no SDK, network, rendering or action dispatch.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const ROOT='/APPS/hisenseUI_applications/UI/launcher';
function object(v){return v!==null&&typeof v==='object'&&!Array.isArray(v);}
function label(v){if(typeof v!=='string'||!v.length||Buffer.byteLength(v)>240||/[\x00-\x1f\x7f]/.test(v)||Buffer.from(v).toString()!==v)throw Error('invalid app name');return v;}
function appId(v){if(Number.isSafeInteger(v))v=String(v);if(typeof v!=='string'||!(/^[1-9][0-9]{0,8}$/).test(v))throw Error('invalid runtime app ID');return v;}
function rows(v){if(!Array.isArray(v)||v.length>128)throw Error('app list limit');return v;}
// launchable: app IDs whose stock launch fields are complete (native_app_profile
// createBrowserApps().launchable). A UI marker only; the broker re-resolves.
function snapshot({cloud,installed,backup,locked={},hotel={}},seed={apps:[],inputs:[]},artwork=new Map(),launchable=new Set()){
 if(!object(cloud)||!object(installed)||!object(backup)||!object(locked)||!object(hotel))throw Error('invalid catalog document');
 const apps=new Map(),icons=new Map(rows(seed.apps).filter(x=>object(x)&&typeof x.iconKey==='string'&&/^[A-Za-z0-9_-]{1,80}$/.test(x.iconKey)).map(x=>[String(x.id),x.iconKey]));
 if(!(artwork instanceof Map)||artwork.size>128)throw Error('invalid artwork map');
 for(const [id,key]of artwork){if(appId(id)!==id||typeof key!=='string'||!/^photo_[a-f0-9]{64}$/.test(key))throw Error('invalid artwork entry');icons.set(id,key);}
 const add=(id,name,seen)=>{if(id==='vidaa-home')return;id=appId(id);if(seen.has(id))throw Error('duplicate runtime app ID');seen.add(id);if(id==='206')return;const row={id,name:label(name),locked:Object.hasOwn(locked,id)||Object.hasOwn(hotel,id)};if(launchable.has(id))row.launchable=true;if(icons.has(id))row.iconKey=icons.get(id);apps.set(id,row);};
 const columns=cloud.columns??[];if(!Array.isArray(columns)||columns.length>128)throw Error('invalid cloud columns');
 const cloudSeen=new Set();for(const tile of rows(columns[0]?.tiles??[])){
  if(!object(tile))throw Error('invalid cloud tile');
  if(!object(tile.appInfo)||!tile.appInfo.url)continue;
  add(tile.appInfo.unifiedAppName,tile.showInfo?.title,cloudSeen);
 }
 // Appinfo is authoritative for this metadata merge when present; the stock
 // cache is only a fallback. Neither source authorizes a native launch.
 const local=installed.AppInfo??backup.storeApps??[],localSeen=new Set();
 for(const row of rows(local)){if(!object(row))throw Error('invalid installed row');add(row.Id,row.Title,localSeen);}
 if(apps.size>128)throw Error('combined app list limit');
 const value={version:1,snapshot:true,apps:[...apps.values()],inputs:rows(seed.inputs)};
 const json=JSON.stringify(value);if(Buffer.byteLength(json)>131072)throw Error('catalog byte limit');return json;
}
function readVendor(file,uid,gid,optional=false){
 let fd;try{fd=fs.openSync(file,fs.constants.O_RDONLY|fs.constants.O_NOFOLLOW|fs.constants.O_NONBLOCK);}catch(e){if(optional&&e.code==='ENOENT')return {};throw e;}
 try{
  const a=fs.fstatSync(fd);if(!a.isFile()||a.nlink!==1||a.uid!==uid||a.gid!==gid||(a.mode&0o002)||a.size<=0||a.size>1048576)throw Error('unsafe vendor metadata');
  const buffer=Buffer.alloc(a.size+1);let used=0;
  while(used<buffer.length){const n=fs.readSync(fd,buffer,used,buffer.length-used,null);if(!n)break;used+=n;}
  const bytes=buffer.subarray(0,used),b=fs.fstatSync(fd);
  if(bytes.length!==a.size||['dev','ino','size','mtimeMs','ctimeMs'].some(k=>a[k]!==b[k])||!Buffer.from(bytes.toString()).equals(bytes))throw Error('vendor metadata changed');
  return JSON.parse(bytes.toString());
 }finally{fs.closeSync(fd);}
}
class NativeCatalog{
 constructor(directory,seed,{planArtwork=null,launchable=null}={}){this.directory=directory;this.seed=seed;this.previous=null;this.planArtwork=planArtwork;this.launchable=launchable;this.artworkPlan=new Map();this.artwork=new Map();const s=fs.lstatSync(directory);if(!s.isDirectory()||(s.mode&0o077))throw Error('unsafe catalog destination');this.identity={dev:s.dev,ino:s.ino};}
 setArtwork(icons){if(!(icons instanceof Map)||icons.size>128)throw Error('invalid artwork map');for(const [id,key]of icons)if(appId(id)!==id||typeof key!=='string'||!/^photo_[a-f0-9]{64}$/.test(key))throw Error('invalid artwork entry');this.artwork=new Map(icons);}
 refresh(admit=null){
  let temporary=null,fd=null,created=null;
  try{
   const s=fs.lstatSync(this.directory);if(!s.isDirectory()||s.dev!==this.identity.dev||s.ino!==this.identity.ino||(s.mode&0o077))throw Error('catalog destination changed');
   const documents={cloud:readVendor(ROOT+'/AllAppsData',311,311),installed:readVendor('/APPS/websdk/Appinfo.json',314,713,true),backup:readVendor(ROOT+'/brugerInfo.json',311,311,true),locked:readVendor(ROOT+'/lockedAppsData',311,311,true),hotel:readVendor(ROOT+'/hotelLockedApp.txt',311,311,true)};
   let launch=new Set();if(this.launchable)try{launch=this.launchable(documents);}catch{launch=new Set();} // Marker failure only refuses launches.
   const json=snapshot(documents,this.seed,this.artwork,launch instanceof Set?launch:new Set());
   if(this.planArtwork)try{this.artworkPlan=this.planArtwork(documents,[readVendor(ROOT+'/cache/cache_appindex.json',311,311,true),readVendor(ROOT+'/cache/cache_storeindex.json',311,311,true)]);}catch{this.artworkPlan=new Map();} // Artwork failure must not suppress fresh lock/catalog data.
   if(json===this.previous)return !admit||admit()===true;
   temporary=path.join(this.directory,'.catalog-'+crypto.randomBytes(12).toString('hex'));
   fd=fs.openSync(temporary,fs.constants.O_WRONLY|fs.constants.O_CREAT|fs.constants.O_EXCL|fs.constants.O_NOFOLLOW,0o444);
   created=fs.fstatSync(fd);fs.writeFileSync(fd,json);fs.fchmodSync(fd,0o444);fs.fsyncSync(fd);const written=fs.fstatSync(fd),named=fs.lstatSync(temporary);if(written.dev!==named.dev||written.ino!==named.ino)throw Error('catalog publication changed');
   // All blocking preparation precedes the final artwork lease check.
   if(admit&&admit()!==true)return false;
   fs.renameSync(temporary,path.join(this.directory,'catalog.json'));temporary=null;this.previous=json;return true;
  }catch{return false;} // Keep the previous snapshot; never publish a partial list.
  finally{if(fd!==null)fs.closeSync(fd);if(temporary&&created)try{const s=fs.lstatSync(temporary);if(s.dev===created.dev&&s.ino===created.ino)fs.unlinkSync(temporary);}catch{}}
 }
}
// Owned by the native C++ launcher supervisor, not a JS rendering worker.
// The admission callback checks the current process lifetime and drawing lease.
class NativeCatalogArtwork {
 constructor(publisher,artwork,{admit}){
  if(typeof admit!=='function')throw Error('missing artwork owner admission');
  this.publisher=publisher;this.artwork=artwork;this.admit=admit;
  this.epoch=0;this.closed=false;this.pending=null;
 }
 allowed(){try{return !this.closed&&this.admit()===true;}catch{return false;}}
 tick(){
  if(this.closed)return Promise.resolve(false);
  const available=this.publisher.refresh();
  if(this.pending)return this.pending;
  if(!available||!this.artwork||!this.allowed())return Promise.resolve(available);
  const epoch=this.epoch;
  const run=async()=>{
   try{
    const icons=await this.artwork.refresh(this.publisher.artworkPlan);
    // cancel + re-acquire is a different lease even if admission is true again.
    if(epoch!==this.epoch||!this.allowed())return false;
    const previous=this.publisher.artwork;
    this.publisher.setArtwork(icons);
    if(!this.publisher.refresh(()=>this.allowed()&&epoch===this.epoch)){this.publisher.setArtwork(previous);return false;}
    return true;
   }catch{return false;}
  };
  this.pending=run().finally(()=>{this.pending=null;});return this.pending;
 }
 cancel(){this.epoch++;if(this.artwork)this.artwork.cancel();}
 async close(){this.closed=true;this.cancel();if(this.artwork)await this.artwork.close();if(this.pending)await this.pending;}
}
module.exports={snapshot,NativeCatalog,NativeCatalogArtwork};
