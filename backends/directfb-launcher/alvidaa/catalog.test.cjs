'use strict';
// Deferred offline checks; no SDK, network, or TV access.
const test=require('node:test'),assert=require('node:assert/strict');
const fs=require('node:fs'),os=require('node:os'),path=require('node:path');
const {normalizeCatalog,readCatalog}=require('./catalog.cjs');
test('captured metadata is explicitly a snapshot, not action authority',()=>{
 const c=normalizeCatalog({apps:[{appId:42,appName:'Plex',url:'https://invalid/',launch:true},{appId:206,appName:'Home'}],sources:[{sourceId:9,rename:'Console',has_signal:'1',sourceLocked:true},{sourceId:10,name:'HDMI 4'}]});
 assert.equal(c.snapshot,true);assert.deepEqual(c.apps,[{id:'42',name:'Plex',locked:false}]);
 assert.equal(c.inputs[0].connected,true);assert.equal(c.inputs[0].locked,true);assert.equal(c.inputs[1].connected,null);
});
test('catalog rejects duplicate IDs, traversal artwork and malformed text',()=>{
 assert.throws(()=>normalizeCatalog({apps:[{id:'42'},{id:42}],inputs:[]}));
 assert.throws(()=>normalizeCatalog({apps:[{id:'42',iconName:'../secret.png'}],inputs:[]}));
 assert.throws(()=>normalizeCatalog({apps:[{id:'42',name:'bad\u0000name'}],inputs:[]}));
 assert.throws(()=>normalizeCatalog({apps:[],inputs:Array.from({length:129},(_,id)=>({id}))}));
});
test('catalog file reader rejects links and writable-by-others files',t=>{
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'alvidaa-catalog-'));t.after(()=>fs.rmSync(dir,{recursive:true,force:true}));
 const file=path.join(dir,'catalog.json');fs.writeFileSync(file,JSON.stringify({apps:[],inputs:[]}),{mode:0o600});
 assert.equal(readCatalog(file).snapshot,true);
 fs.symlinkSync(file,path.join(dir,'link'));assert.throws(()=>readCatalog(path.join(dir,'link')));
 fs.chmodSync(file,0o666);assert.throws(()=>readCatalog(file));
});
