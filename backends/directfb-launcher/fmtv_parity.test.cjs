'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),vm=require('node:vm');
const {readSources}=require('../../tools/launcher-host/native-web-program.cjs');
const {Controller}=require('./fmtv/controller.cjs');
const {layout}=require('./fmtv/scene.cjs');
const sources=readSources();
const nightBody=sources['data.js'].match(/isNight: function \(at\) \{([\s\S]*?)\n    \},/)[1];
function controller(now){return new Controller({apps:[{id:'42',title:'Plex'}],appIds:['42'],now,prefs:{language:'en'}});}
test('native auto theme agrees with pinned upstream numeric forecast times',()=>{
 const ui=controller(Date.now),weather={sunrise:new Date(2026,5,12,4,35).getTime(),sunset:new Date(2026,5,12,21,15).getTime()};
 for(const theme of ['auto','dark','light']){ui.prefs.theme=theme;
  for(let minute=0;minute<1440;minute+=5){const at=new Date(2026,5,12,0,minute).getTime();const expected=vm.runInNewContext('(function(at){'+nightBody+'})(at)',{at,weather,Date,Prefs:{theme:()=>theme}});assert.equal(layout(ui,at,weather).dark,expected,`${theme} minute ${minute}`);}
 }
});
test('idle saver waits under every archived sheet but not the drawer',()=>{
 let now=100;const ui=controller(()=>now);now+=300001;
 for(const zone of ['apps','settings','edit','language']){ui.open(zone);assert.equal(ui.tick(),false,zone);assert.equal(ui.saver,false);}
 ui.open('drawer');assert.equal(ui.tick(),true);
});
test('saver uses eligible photos, entry-relative 12-second cadence, date and wake-only input',()=>{
 assert.match(sources['home.js'],/saverTimer = setTimeout\(next, 12000\)/);
 let now=new Date(2026,5,12,12,0).getTime();const ui=controller(()=>now);now+=300001;const start=now;
 const data={showcase:[{title:'Unavailable app',appId:'99',imageKey:'photo_bad'},{title:'Missing artwork',appId:'42'},{title:'First',appId:'42',imageKey:'photo_first'},{title:'Second',appId:'42',imageKey:'photo_second'}]};
 ui.showcase=data.showcase;ui.tick();
 const scene=()=>layout(ui,now,data).commands;
 const photo=()=>scene().filter(c=>c.op===5).at(-1)?.text;
 assert.equal(photo(),'photo_first');now=start+11999;assert.equal(photo(),'photo_first');now=start+12000;assert.equal(photo(),'photo_second');
 const labels=scene().filter(c=>c.op===2).map(c=>c.text);
 assert.ok(labels.includes(ui.locale.date('format|h:mm',now)));
 assert.ok(labels.includes(ui.locale.date('format|EEEE, MMMM d',now)));
 assert.ok(labels.includes('Second'));
 ui.showcase=[{title:'Updated feed',appId:'42',imageKey:'photo_new'}];
 assert.equal(photo(),'photo_second','active saver keeps its entry snapshot');
 ui.showcase=data.showcase;
 const index=ui.index;ui.key('right');assert.equal(ui.saver,false);assert.equal(ui.index,index);ui.key('right',false);
 now+=300001;ui.tick();assert.equal(photo(),'photo_first');
});
test('clock-only saver does not advance the photo sequence and visibility clears its snapshot',()=>{
 let now=0;const ui=controller(()=>now);now=300001;ui.tick();now+=36000;assert.equal(ui.wake(),true);assert.equal(ui.saverIndex,0);
 ui.showcase=[{appId:'42',title:'First',imageKey:'photo_first'}];now+=300001;ui.tick();assert.equal(ui.view().saverPhotos.length,1);
 ui.visibility(false);assert.equal(ui.saver,false);assert.equal(ui.view().saverPhotos,null);assert.equal(ui.saverIndex,1);
});
