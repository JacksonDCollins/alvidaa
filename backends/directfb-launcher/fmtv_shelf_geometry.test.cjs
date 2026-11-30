'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const {Controller}=require('./fmtv/controller.cjs');const {layout,encode}=require('./fmtv/scene.cjs');
test('sheets retain translucent white focus and archived toggle geometry',()=>{
 const ui=new Controller();ui.open('settings');const {commands}=layout(ui,0);
 const focus=commands.find(c=>c.op===1&&c.x===590&&c.y===260);
 assert.equal(focus.color,0x21ffffff);assert.equal(focus.h,70);
 assert.ok(commands.some(c=>c.op===1&&c.w===78&&c.h===44&&c.color===0xff3fd69b));
 assert.ok(commands.some(c=>c.op===1&&c.w===36&&c.h===36&&c.color===0xffffffff));
 assert.doesNotThrow(()=>encode(commands));
});
test('shelf uses archived 16:9 tiles, 48px gaps, 1.2 focus scale and 560px drawer lift',()=>{
 for(const count of [0,1,3,8,12]){
  const apps=Array.from({length:count},(_,i)=>({id:String(i),title:i?'App '+i:''}));
  const ui=new Controller({apps,prefs:{shelf:apps.map(a=>a.id)}}),at=new Date(2026,10,7,14,30).getTime();
  const home=layout(ui,at),hits=home.hits.filter(h=>h.zone==='shelf'),n=Math.min(count,8);
  assert.equal(hits.length,n);assert.doesNotThrow(()=>encode(home.commands));
  const tw=Math.min(224,(1760-Math.max(0,n-1)*48)/Math.max(1,n));
  for(const [i,h] of hits.entries()){assert.ok(Math.abs(h.w/h.h-16/9)<1e-8);assert.ok(Math.abs(h.w-tw*(i===0?1.2:1))<1e-8);}
  assert.ok(home.commands.some(c=>c.op===2&&c.text===ui.locale.date('format|h:mm',at)));
  ui.open('drawer');const drawer=layout(ui,at).hits.filter(h=>h.zone==='shelf');
  for(let i=1;i<hits.length;i++)assert.equal(hits[i].y-drawer[i].y,560);
 }
});
