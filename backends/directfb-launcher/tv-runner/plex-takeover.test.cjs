'use strict';
// Execute the actual takeover startup/receipt/finish block, with host-only child
// and filesystem fixtures. No bootstrap, mount, vendor process or TV execution.
const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
const {EventEmitter}=require('node:events');
const source=fs.readFileSync(__dirname+'/takeover.cjs','utf8');
test('Plex trial runtime data cannot combine with other modes',()=>{
 const guards=source.slice(source.indexOf(' if(data.plexTrial&&'),source.indexOf(' const before=baseline()'));
 const valid={plexTrial:true,fmtv:true,nativeAlvidaa:true,nativePlex:true,nativeExit:true,nativeCycles:1};
 vm.runInNewContext(guards,{data:valid});
 for(const change of [{fmtv:false},{nativeAlvidaa:false},{nativePlex:false},{nativeExit:false},{interactive:true},{statusOnly:true},{navigationOnly:true},{nativeCycles:2}])
  assert.throws(()=>vm.runInNewContext(guards,{data:{...valid,...change}}));
});
const block=source.slice(source.indexOf('  let firstFrame=0,'),source.indexOf('\n finally{'));
async function run(mode='clean'){
 let now=1000,waits=0,alive=true,ticks=0,artworkCancels=0;
 const output=[],writes=[],kills=[];
 const child=new EventEmitter();child.pid=7;
 child.stdout=new EventEmitter();child.stderr=new EventEmitter();
 child.stdio=Array.from({length:9},()=>new EventEmitter());
 const id={pid:7,start:'1',exe:'/trial',uids:[311]};
 const row=e=>child.stdio[3].emit('data',Buffer.from(JSON.stringify(e)+'\n'));
 const close=(code,signal=null)=>{alive=false;child.emit('close',code,signal);};
 for(let i=0;i<9;i++){child.stdio[i].writable=true;child.stdio[i].write=s=>{
  writes.push(s);
  if(s==='ui-plex-finish 2\n'){
   if(mode==='hang')return;
   if(mode!=='missing-release')row({stage:'graphics-released'});
   row({stage:'unregister-returned',result:0});row({stage:'replacement-exit'});
   if(alive)close(mode==='forced'?126:0);
  }
 };}
 class Broker{
  constructor(){this.generation=1;this.native=false;this.returnSent=false;this.failed=false;}
  handle(e){if(mode==='callback-throw'&&e.stage==='first-frame')throw Error('fixture receipt failure');if(e.stage==='redraw')this.returnSent=true;}
  fail(){this.failed=true;}
 }
 const data={plexTrial:true,fmtv:true,nativePlex:true,nativeExit:true,nativeCycles:1,plexTrialSource:`module.exports.PlexTrial=class {
 constructor(send,emit,now,{admit}){this.admit=admit;this.returned=false;this.deadline=now+300000;}
 handle(e){if(e.stage==='plex-trial-frame'&&e.generation===2)this.returned=true;}
 tick(now,owned){if(!owned)throw Error('active tick before startup');this.admit();globalThis.__tick();return this.returned;}
 };`};
 const context={data,child,childId:id,spawnId:id,ready:false,registered:false,closed:false,nativeDrawing:false,artwork:null,catalogArtwork:{cancel:()=>{artworkCancels++;}},ui:null,
  out:[],err:[],receipts:[],heart:null,rasterPending:'',rasterSummary:'',rasterSplit:'',rasterLines:[],fs:{readFileSync:()=> 'MemAvailable: 262144 kB\n'},NativeService:Broker,appMessages:{},
  emit:e=>output.push(e),Date:{now:()=>now},identity:()=>alive?id:null,same:(a,b)=>!!a&&a.pid===b.pid&&a.start===b.start&&a.exe===b.exe,
  baseline:()=>[],originals:['system','tv','stock','app'],before:[],checkPlexProfile:()=>true,checkBrowserFirmware:()=>true,browserApps:null,guardOwned:()=>true,admitMemory:()=>{},
  consume:()=>true,Buffer,process:{},setInterval:()=>1,clearInterval:()=>{},setTimeout:fn=>{if(mode==='hang')queueMicrotask(fn);return 1;},clearTimeout:()=>{},
  ownedKill:(_,signal)=>{kills.push(signal);if(alive)close(null,signal);},
  __tick:()=>{ticks++;},
  sleep:async ms=>{
   now+=ms;++waits;
   if(mode==='timeout')return;
   if(waits===1){
    if(mode==='malformed'){child.stdio[3].emit('data',Buffer.from('not-json\n'));return;}
    row({stage:'replacement-ready'});row({stage:'registration-returned',result:0});row({stage:'first-frame'});
   }else if(waits===2){row({stage:'redraw'});row({stage:'plex-trial-frame',generation:2});}
  },
  __fmtvHostGone:()=>false};
 context.global=context;
 vm.createContext(context);
 await vm.runInContext('(async()=>{try{\n'+block+'\n})()',context);
 return {output,writes,kills,waits,ticks,artworkCancels};
}
test('actual takeover waits for startup receipts, dispatches lifecycle, and finishes without SIGTERM',async()=>{
 const f=await run();assert.ok(f.waits>=2&&f.ticks>=1);assert.ok(f.artworkCancels>=2);
 assert.ok(f.writes.includes('ui-plex-finish 2\n'));assert.deepEqual(f.kills,[]);
 assert.ok(f.output.some(e=>e.stage==='trial-ended'&&e.result.code===0));
});
test('actual startup remains bounded before active ownership tick',async()=>{
 const f=await run('timeout');assert.equal(f.ticks,0);assert.ok(f.waits<=150);
 assert.ok(f.output.some(e=>e.stage==='trial-error'&&e.message==='Plex startup timeout'));
});
for(const mode of ['callback-throw','malformed','forced','missing-release','hang'])test('actual receipt/finish failure follows controlled failure: '+mode,async()=>{
 const f=await run(mode);
 assert.ok(f.output.some(e=>e.stage==='trial-error'));
 assert.ok(!f.output.some(e=>e.stage==='trial-ended'));
 assert.ok(f.kills.includes('SIGKILL'));assert.ok(!f.kills.includes('SIGTERM'));
});

test('GPU tuning env reaches the UI child environment only, and renderer lines are reported',()=>{
  assert.match(source,/cp\.spawn\(file,[^\n]*\{env:\{\.\.\.env,\.\.\.\(Number\.isInteger\(data\.gpuSwapInterval\)/);
  assert.match(source,/\/gpu=failed\/\.test\(line\)/);
  assert.match(source,/ALVIDAA_GPU_SWAP_INTERVAL:String\(data\.gpuSwapInterval\)/);
  assert.match(source,/ALVIDAA_GPU_FINISH:'1'/);
  assert.equal((source.match(/ALVIDAA_GPU/g)||[]).length,2);
  assert.match(source,/startsWith\('fmtv-raster:'\)/);
  assert.match(source,/startsWith\('fmtv-raster: gpu_ms '\)/);
  assert.match(source,/raster:rasterLines\.concat\(rasterSummary\|\|\[\],rasterSplit\|\|\[\]\)/);
});
