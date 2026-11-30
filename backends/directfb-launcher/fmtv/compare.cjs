#!/usr/bin/env node
'use strict';
// Offline static-state comparison: archived browser reference versus actual C
// renderer. Chromium is only the reference viewer, never the TV implementation.
const fs=require('node:fs'),path=require('node:path'),os=require('node:os'),http=require('node:http'),assert=require('node:assert/strict');
const {execFile,spawn}=require('node:child_process');const run=require('node:util').promisify(execFile);
const root=path.resolve(__dirname,'../../..');
const {readSources}=require(path.join(root,'tools/launcher-host/native-web-program.cjs'));
const {page}=require(path.join(root,'tools/launcher-host/preview-native-web.cjs'));
const {createEngine}=require(path.join(root,'tools/launcher-host/native-feed-engine.cjs'));
const {build}=require('../emulator/build.cjs');const {prepareAssets}=require('./assets.cjs');
const {Controller}=require('./controller.cjs');const {layout,encode}=require('./scene.cjs');
const NOW=Date.UTC(2026,10,7,14,30);
async function render(binary,assets,directory,name,commands){
 const scene=path.join(directory,name+'.scene'),image=path.join(directory,name+'.bmp');fs.writeFileSync(scene,encode(commands));
 const child=spawn(binary,[image,'0','none','HOST-EMULATOR-ONLY',assets,scene]);let out='',errors='';
 child.stdout.on('data',b=>{out+=b;if(out.includes('"event":"frame"')&&!child.stdin.writableEnded)child.stdin.end('stop\n');});child.stderr.on('data',b=>{errors+=b;});
 const timer=setTimeout(()=>child.kill('SIGKILL'),10000);
 try{const code=await new Promise((resolve,reject)=>{child.on('error',reject);child.on('close',resolve);});assert.equal(code,0,errors);assert.ok(fs.existsSync(image));assert.ok(out.includes('"event":"frame"'));}
 finally{clearTimeout(timer);}
}
async function main(){
 process.env.TZ='UTC';const disk=fs.statfsSync(os.tmpdir());assert.ok(disk.bavail*disk.bsize>=8*1024**3,'host disk reserve');
 assert.ok(Number(fs.readFileSync('/proc/meminfo','utf8').match(/^MemAvailable:\s+(\d+)/m)[1])>=4*1024**2,'host memory reserve');
 const directory=process.argv[2]?path.resolve(process.argv[2]):fs.mkdtempSync(path.join(os.tmpdir(),'fmtv-compare-'));
 if(process.argv[2])fs.mkdirSync(directory,{mode:0o700});
 const sources=readSources(),binary=build(directory,{fmtv:true}),assets=prepareAssets(path.join(directory,'assets'));
 const views=['home','night','drawer','settings','apps','language','shelf','saver'];
 const server=http.createServer((req,res)=>{
  const u=new URL(req.url,'http://127.0.0.1');
  if(u.pathname==='/preview'){
   const view=u.searchParams.get('view');if(!views.includes(view)){res.writeHead(404);res.end();return;}
   const capture='<script>TV.apps(function(a){TV.inputs(function(i){document.documentElement.setAttribute("data-fixture",JSON.stringify({apps:a,inputs:i}));});});</script>';
   res.setHeader('Content-Type','text/html; charset=utf-8');res.end(page(false,view,sources,null,null).replace('</body>',capture+'</body>'));return;
  }
  const name=u.pathname.slice(1);if(!/^[a-zA-Z0-9_./-]+$/.test(name)||name.split('/').includes('..')){res.writeHead(404);res.end();return;}
  try{const body=fs.readFileSync(path.join(root,'tools/launcher-host/third-party/free-my-tv/upstream',name));res.setHeader('Content-Type',name.endsWith('.css')?'text/css':name.endsWith('.ttf')?'font/ttf':name.endsWith('.svg')?'image/svg+xml':name.endsWith('.png')?'image/png':'text/javascript');res.end(body);}catch{res.writeHead(404);res.end();}
 });
 await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
 try{
  for(const view of views){
   const profile=fs.mkdtempSync(path.join(directory,'chrome-'));let dom;
   try{({stdout:dom}=await run('/usr/bin/chromium',['--headless=new','--disable-gpu','--no-proxy-server','--no-first-run','--user-data-dir='+profile,
    '--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE localhost, EXCLUDE 127.0.0.1','--window-size=1920,1080','--force-device-scale-factor=1','--hide-scrollbars','--virtual-time-budget=3000',
    '--screenshot='+path.join(directory,'reference-'+view+'.png'),'--dump-dom','http://127.0.0.1:'+server.address().port+'/preview?view='+view],{timeout:30000,maxBuffer:4*1024*1024}));}
   finally{fs.rmSync(profile,{recursive:true,force:true});}
   assert.ok(dom.includes('data-test-ready="true"'),view+' reference readiness');assert.ok(!dom.includes('data-test-error='),view+' reference error');
   const encoded=/data-fixture="([^"]+)"/.exec(dom);assert.ok(encoded,'reference catalog');
   const fixture=JSON.parse(encoded[1].replace(/&quot;/g,'"').replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&#39;/g,"'").replace(/&amp;/g,'&'));
   const apps=fixture.apps.map(a=>({id:a.id,title:a.title,iconKey:/^icons\/[\w-]+\.(svg|png)$/.test(a.icon||'')?'icon_'+path.basename(a.icon).replace(/\.[^.]+$/,''):null}));
   const inputs=fixture.inputs.map(i=>({id:String(i.id),title:i.label||'Live TV',key:i.key,connected:i.connected===true}));
   const prefs={theme:view==='night'?'dark':'auto',language:'auto'};
   const ui=new Controller({apps,inputs,prefs,now:()=>NOW});
   // Clock freeze is confined to this in-memory reference fixture.
   const fixed={...sources,'i18n.js':'var RealDate=Date;Date=class extends RealDate{constructor(...a){super(...(a.length?a:['+NOW+']));}static now(){return '+NOW+';}};Math.random=function(){return 0;};\n'+sources['i18n.js']};
   const engine=createEngine({sources:fixed,context:{apps,prefs:JSON.stringify(prefs),zone:'Australia/Brisbane',language:'en-US'},request:async()=>({status:503,body:null})});
   try{
    engine.refresh();await new Promise(resolve=>setTimeout(resolve,20));const data=engine.presentation();
    if(['drawer','settings','apps','language'].includes(view))ui.open(view);if(view==='shelf')ui.open('edit');
    if(view==='saver'){ui.saver=true;ui.saverAt=NOW;}
    await render(binary,assets,directory,'native-'+view,layout(ui,NOW,data).commands);
    fs.writeFileSync(path.join(directory,'fixture-'+view+'.json'),JSON.stringify({at:NOW,apps,inputs,prefs,data},null,2)+'\n');
   }finally{engine.stop();}
   console.log(view+' reference/native rendered');
  }
  console.log('Static comparison artifacts: '+directory);
 }finally{await new Promise(resolve=>server.close(resolve));}
}
if(require.main===module)main().catch(error=>{console.error(error);process.exitCode=1;});
