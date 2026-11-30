'use strict';
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {execFile}=require('node:child_process');
const https=require('node:https');
const {promisify}=require('node:util');
const run=promisify(execFile);
const {Controller}=require('./controller.cjs');
const {createLocale}=require('./locale.cjs');
const {layout,encode}=require('./scene.cjs');
const {PreferenceStore,atomic,readPrivate}=require('./store.cjs');
const {createEngine}=require('../../../tools/launcher-host/native-feed-engine.cjs');
const {download}=require('../../../tools/launcher-host/native-feed-images.cjs');
const digest=s=>crypto.createHash('sha256').update(s).digest('hex');
class Runtime {
 constructor({directory,assets,stateDirectory=directory,apps,inputs=[],appIds=[],inputIds=[],settings=false,dispatch,
   redraw=()=>{},network=false,token='',zone='',now=Date.now,request,downloadImage=null}={}){
  this.assets=assets;this.imagesDirectory=directory;this.scene=path.join(directory,'fmtv.scene');this.store=new PreferenceStore(stateDirectory);
  this.now=now;this.redraw=redraw;this.network=network===true;this.token=token;this.zone=zone;this.request=request;
  this.downloadImage=downloadImage||((url,signal)=>download(url,(u,options,callback)=>https.get(u,{...options,signal},callback)));
  this.imageAttempts=new Map();this.active=false;this.disposed=false;this.cache={};this.cacheFile=path.join(this.store.directory,'fmtv-feed-cache.json');this.data={};this.hits=[];this.pending=null;this.controller=null;
  const storedCache=readPrivate(this.cacheFile,6*1024*1024);
  if(storedCache){try{const parsed=JSON.parse(storedCache);if(parsed.version===1&&parsed.cache&&typeof parsed.cache==='object')this.cache=parsed.cache;}catch{/* Feed caches are disposable; preferences are not. */}}
  this.cacheHash=digest(JSON.stringify(this.cache));
  const localeFile=path.join(assets,'locales.json');let tables;
  try{const st=fs.lstatSync(localeFile);if(!st.isFile()||st.size>131072)throw new Error('locale table limit');tables=JSON.parse(fs.readFileSync(localeFile,'utf8'));}
  catch(error){throw new Error('Native locale assets unavailable',{cause:error});}
  this.tables=tables;
  this.controller=new Controller({apps,inputs,appIds,inputIds,settings,now,locale:createLocale({tables}),prefs:this.store.load(),
   save:p=>{this.store.save(p);if(this.engine)this.engine.setPreferences(p);},
   dispatch:intent=>{const accepted=dispatch?.(intent)===true;if(accepted&&intent.type==='launch')this.pause();return accepted;}});
 }
 resume(){
  if(this.disposed)throw new Error('UI runtime closed');
  if(this.active)return;
  this.abort=new AbortController();this.active=true;this.controller.visibility(true);
  if(!this.engine){this.engine=createEngine({context:{apps:this.controller.apps,prefs:JSON.stringify(this.controller.prefs),zone:this.zone,language:this.controller.locale.locale},
   nativeLocale:this.tables,token:this.token,cache:this.cache,request:this.network?this.request:async()=>({status:503,body:null}),onChange:()=>{if(this.active)queueMicrotask(()=>this.updateData());}});}
  this.updateData();if(this.network)this.engine.refresh();
  this.timer=setInterval(()=>{if(!this.active)return;const at=this.now();const changed=this.controller.tick();const stamp=Math.floor(at/(this.controller.saver&&this.controller.saverPhotos?.length?100:60000));if(changed||stamp!==this.stamp){this.stamp=stamp;this.updateData();}},100);this.timer.unref();
 }
 updateData(){
  if(!this.active||!this.engine)return;
  const raw=this.engine.presentation();this.cache=this.engine.snapshot().cache;
  const cacheHash=digest(JSON.stringify(this.cache));
  if(cacheHash!==this.cacheHash){try{atomic(this.cacheFile,JSON.stringify({version:1,cache:this.cache}));this.cacheHash=cacheHash;}catch{/* Offline cache persistence must not revoke display ownership. */}}
  const card=p=>({id:p.id,title:p.title,meta:p.meta,appId:p.appId,imageKey:p.imageUrl?'photo_'+digest(p.imageUrl):null});
  this.controller.feed=Object.fromEntries(Object.entries(raw.picks).map(([k,v])=>[k,v.map(card)]));
  this.controller.currency=raw.currency;
  this.data={...raw,picks:undefined,showcase:raw.showcase.map(card)};
  this.controller.showcase=this.data.showcase;
  const first=this.controller.cards[0];this.data.backdropKey=first?.imageKey?first.imageKey+'_blur':null;
  this.controller.index=Math.max(0,Math.min(this.controller.index,Math.max(0,this.controller.items().length-1)));
  this.paint();
  if(this.network&&!this.pending){
   const urls=[...new Set(raw.showcase.map(p=>p.imageUrl).filter(Boolean))].slice(0,9);
   this.pending=this.images(urls).finally(()=>{this.pending=null;});
  }
 }
 async images(urls){
  const owner=this.abort;
  for(const url of urls){
   if(!this.active||this.disposed||owner.signal.aborted||owner!==this.abort)break;
   if((this.imageAttempts.get(url)||0)>this.now())continue;
   this.imageAttempts.set(url,this.now()+300000);if(this.imageAttempts.size>64)this.imageAttempts.delete(this.imageAttempts.keys().next().value);
   const key='photo_'+digest(url),file=path.join(this.imagesDirectory,key+'.rgba');
   if(fs.existsSync(file))continue;
   const temp=path.join(this.imagesDirectory,'.download-'+crypto.randomBytes(8).toString('hex'));
   try{
    const space=fs.statfsSync(this.imagesDirectory);if(space.bavail*space.bsize<65*1024*1024)break;
    const bytes=await this.downloadImage(url,owner.signal);if(!this.active||this.disposed||owner.signal.aborted||owner!==this.abort)break;
    if(bytes.length>4*1024*1024)continue;
    fs.writeFileSync(temp,bytes,{mode:0o600,flag:'wx'});
    await run(path.join(this.assets,'image-asset'),[temp,file,'1280','720'],{timeout:10000,maxBuffer:4096,signal:owner.signal});
    await run(path.join(this.assets,'image-asset'),[temp,path.join(this.imagesDirectory,key+'_blur.rgba'),'48','27'],{timeout:10000,maxBuffer:4096,signal:owner.signal});
    if(this.active&&owner===this.abort)this.paint(true);
   }catch{/* Bounded cache/image failure keeps the offline UI usable. */}
   finally{fs.rmSync(temp,{force:true});}
  }
  if(this.disposed||owner.signal.aborted||owner!==this.abort)return;
  // Retain bounded recent public artwork; never remove font/static assets.
  const retained=new Set((this.controller.saverPhotos||[]).map(p=>p.imageKey+'.rgba'));
  const photos=fs.readdirSync(this.imagesDirectory).filter(n=>/^photo_[a-f0-9]{64}(_blur)?\.rgba$/.test(n)).map(n=>({name:n,st:fs.lstatSync(path.join(this.imagesDirectory,n))})).sort((a,b)=>Number(retained.has(b.name))-Number(retained.has(a.name))||b.st.mtimeMs-a.st.mtimeMs);
  let bytes=0;for(const p of photos){bytes+=p.st.size;if(bytes>32*1024*1024)fs.unlinkSync(path.join(this.imagesDirectory,p.name));}
 }
 paint(force=false){
  if(!this.active)return;
  const scene=layout(this.controller,this.now(),this.data),bytes=encode(scene.commands),hash=digest(bytes);
  this.hits=scene.hits;if(hash===this.hash&&!force)return;
  this.revision=(this.revision||0)+1;atomic(this.scene,encode(scene.commands,this.revision));this.hash=hash;this.redraw();
 }
 key(key,action='tap'){
  if(!this.active)return false;
  const k=key==='select'?'ok':key;
  if(!['tap','press','release'].includes(action))throw new Error('invalid key action');
  const before=this.controller.zone,index=this.controller.index,origin=this.hits?.find(h=>h.zone===before&&h.index===index);
  const changed=this.controller.key(k,action!=='release');if(action==='tap')this.controller.key(k,false);
  if(changed&&this.active){
   const after=this.controller.zone;
   if(before==='top'&&after==='cards')this.controller.index=index<3?0:Math.max(0,this.controller.cards.length-1);
   if(origin&&['cards:shelf','shelf:cards','shelf:drawer','drawer:shelf'].includes(before+':'+after)){
    const targets=layout(this.controller,this.now(),this.data).hits.filter(h=>h.zone===after),x=origin.x+origin.w/2;
    targets.sort((a,b)=>Math.abs(a.x+a.w/2-x)-Math.abs(b.x+b.w/2-x));if(targets.length)this.controller.index=targets[0].index;
   }
   this.updateData();
  }
  return changed;
 }
 pointer(x,y,activate=false){
  if(!this.active||!Number.isFinite(x)||!Number.isFinite(y)||x<0||y<0||x>=1920||y>=1080)return false;
  if(this.controller.wake()){this.paint();return true;}
  const target=this.hits.findLast(h=>x>=h.x&&y>=h.y&&x<h.x+h.w&&y<h.y+h.h);if(!target)return false;
  this.controller.open(target.zone,target.index);this.controller.lastActivity=this.now();
  if(target.zone==='top'&&target.index<3)this.controller.tab=target.index;
  if(activate)return this.key('select');this.paint();return true;
 }
 pause(){this.active=false;this.abort?.abort();clearInterval(this.timer);this.controller.visibility(false);if(this.engine){this.cache=this.engine.snapshot().cache;this.engine.stop();this.engine=null;}}
 async close(){this.pause();this.disposed=true;if(this.pending)await this.pending;}
}
module.exports={Runtime};
