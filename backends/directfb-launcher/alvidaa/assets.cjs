'use strict';
// Build-time conversion only; this module is never loaded by the native UI.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {execFileSync}=require('node:child_process');
const {prepareAssets:baseAssets}=require('../fmtv/assets.cjs');
function prepareAssets(directory,{catalog,artRoot}={}){
 baseAssets(directory);
 const root=path.join(__dirname,'reference'),pins=JSON.parse(fs.readFileSync(path.join(__dirname,'sources.json'),'utf8'));
 const digest=b=>crypto.createHash('sha256').update(b).digest('hex');
 for(const [name,pin] of Object.entries(pins.referenceFiles)){
  const bytes=fs.readFileSync(path.join(root,name));if(digest(bytes)!==pin)throw Error('alvidaa source pin mismatch: '+name);
  if(!name.endsWith('.svg'))continue;
  const input=path.join(directory,'.alvidaa-art.png');
  try{
   const svg=bytes.toString().replaceAll('currentColor','#ffffff');
   fs.writeFileSync(input,execFileSync('rsvg-convert',['-w','512','-h','512'],{input:svg,timeout:5000,maxBuffer:4*1024*1024}),{mode:0o600});
   execFileSync(path.join(directory,'image-asset'),['--compress',input,path.join(directory,'art_'+path.basename(name,'.svg')+'.rgba'),'512','512'],{timeout:5000});
  }finally{fs.rmSync(input,{force:true});}
 }
 const wallpaper=path.join(directory,'.alvidaa-wallpaper.png');
 try{
  fs.writeFileSync(wallpaper,require('./reference/wallpaper.cjs').render(),{mode:0o600});
  execFileSync(path.join(directory,'image-asset'),['--compress',wallpaper,path.join(directory,'wallpaper.rgba'),'1920','1080'],{timeout:10000});
 }finally{fs.rmSync(wallpaper,{force:true});}
 fs.copyFileSync(path.join(root,'LICENSE'),path.join(directory,'LICENSE-alvidaa.txt'));
 fs.copyFileSync(path.join(root,'input-art/README.md'),path.join(directory,'LICENSE-device-art.txt'));
 if(catalog){
  const result=require('./catalog.cjs').prepareCatalog(catalog,directory,{artRoot});
  fs.writeFileSync(path.join(directory,'catalog.json'),JSON.stringify(result.catalog)+'\n',{mode:0o600});
  fs.writeFileSync(path.join(directory,'catalog-import.json'),JSON.stringify({warnings:result.warnings,artworkBytes:result.artworkBytes})+'\n',{mode:0o600});
 }
 const manifest=JSON.parse(fs.readFileSync(path.join(directory,'assets.json'),'utf8'));
 for(const name of fs.readdirSync(directory).filter(n=>n!=='assets.json')){const b=fs.readFileSync(path.join(directory,name));manifest.files[name]={bytes:b.length,sha256:digest(b)};}
 manifest.alvidaaRevision=pins.revision;
 fs.writeFileSync(path.join(directory,'assets.json'),JSON.stringify(manifest,null,2)+'\n',{mode:0o600});
 return directory;
}
module.exports={prepareAssets};
