'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const {Controller}=require('./fmtv/controller.cjs');
const {layout,encode}=require('./fmtv/scene.cjs');
test('drawer preserves all six forecast hours and localized sunrise/sunset',()=>{
 const at=new Date(2026,5,12,12).getTime(),sunrise=new Date(2026,5,12,4,35).getTime(),sunset=new Date(2026,5,12,21,15).getTime();
 const ui=new Controller();ui.open('drawer');
 const hours=Array.from({length:6},(_,i)=>({time:`${13+i}:00`,temperature:`${20+i}°`,symbol:'sunny'}));
 for(const language of ['en','de','ja']){
  ui.locale.set(language);
  const frame=layout(ui,at,{city:'Fixture city',sunrise,sunset,weather:{temperature:'20°',condition:'Sunny',symbol:'sunny',range:'H:25° L:15°',hours,stale:''}});
  const labels=frame.commands.filter(c=>c.op===2).map(c=>c.text);
  for(const h of hours){assert.ok(labels.includes(h.time));assert.ok(labels.includes(h.temperature));}
  for(const [key,time] of [['Sunrise {time}',sunrise],['Sunset {time}',sunset]])assert.ok(labels.includes(ui.locale.format(key,{time:ui.locale.date('format|h:mm a',time)})));
  assert.equal(frame.commands.filter(c=>c.op===3&&c.text==='symbol_sunny').length,7);
  assert.doesNotThrow(()=>encode(frame.commands));
 }
});
