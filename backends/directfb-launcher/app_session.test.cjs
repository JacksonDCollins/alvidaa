'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const {runAppSession} = require('./app_session.cjs');
const clean = {phase:'completed',status:{closed:true,done:{cleanup:true,result:0}}};
function fixture(states, overrides={}) {
  const log=[], abort=new AbortController(); let displays=0, revision=0, time=0;
  const native={
    catalogue:async()=>[{appId:'42',appName:'Plex'}],
    prepare:async appId=>{log.push('prepare');return {appId,nonce:'owned'};},
    launch:async()=>{log.push('launch');},
    waitReturn:async({generation,appId})=>({kind:'return',source:'owned-key-route',fresh:true,appId,generation,sequence:generation}),
    state:async()=>{const state=states.shift();assert.ok(state,'test state exhausted');return {fresh:true,revision:++revision,...state};},
    ...overrides
  };
  const options={native,signal:abort.signal,now:()=>time,launchTimeoutMs:500,
    wait:async()=>{time+=250;}, emit:async event=>log.push(event.phase),
    runDisplay:async({prepare,selectedId})=>{
      displays++;
      if(displays===1){assert.equal(selectedId,null);await prepare('42');log.push('released');return {...clean,selection:'42'};}
      assert.equal(selectedId,'42');return {...clean,selection:null};
    }};
  return {options,log,abort,displays:()=>displays};
}
const app={kind:'app',appId:'42'}, tv={kind:'source',sourceId:'TV'};
test('direct launcher/app/launcher cycle requires admission, release and owned return intent',async()=>{
 const f=fixture([tv,app,tv,tv]);const r=await runAppSession(f.options);
 assert.equal(r.phase,'stopped');assert.equal(f.displays(),2);
 assert.ok(f.log.indexOf('prepare')<f.log.indexOf('released'));
 assert.ok(f.log.indexOf('released')<f.log.indexOf('launch'));
 assert.ok(f.log.includes('returning'));assert.ok(!f.log.includes('home'));
});
test('TV/source observations are not direct return intents',async()=>{
 const f=fixture([tv,app],{waitReturn:async()=>({...tv,fresh:true,generation:1,sequence:1})});
 assert.equal((await runAppSession(f.options)).phase,'blocked');assert.equal(f.displays(),1);
});
test('stale, foreign-generation and untrusted return intents do not open a display',async()=>{
 for(const extra of [{fresh:false},{generation:0},{appId:'foreign'},{appId:undefined},{source:'home-visible'},{sequence:-1}]){
  const f=fixture([tv,app],{waitReturn:async()=>({kind:'return',source:'owned-key-route',fresh:true,appId:'42',generation:1,sequence:1,...extra})});
  assert.equal((await runAppSession(f.options)).phase,'blocked');assert.equal(f.displays(),1);
 }
});
test('missing cleanup blocks launch and prevents another display',async()=>{
 const f=fixture([]);f.options.runDisplay=async({prepare})=>{await prepare('42');return {...clean,status:{closed:true,done:{cleanup:false,result:0}},selection:'42'};};
 const r=await runAppSession(f.options);assert.equal(r.phase,'blocked');assert.ok(!f.log.includes('launch'));
});
test('unprepared selection cannot launch',async()=>{
 const f=fixture([]);f.options.runDisplay=async()=>({...clean,selection:'42'});
 assert.equal((await runAppSession(f.options)).phase,'blocked');assert.ok(!f.log.includes('launch'));
});
test('uncertain launch is never replayed and leaves native control alone',async()=>{
 const f=fixture([tv],{launch:async()=>{f.log.push('launch');throw Error('uncertain reply');}});
 assert.equal((await runAppSession(f.options)).phase,'blocked');assert.equal(f.log.filter(x=>x==='launch').length,1);assert.equal(f.displays(),1);
});
test('stale state blocks rather than returning the launcher',async()=>{
 const f=fixture([tv,{...app,revision:1}]);
 assert.equal((await runAppSession(f.options)).phase,'blocked');assert.equal(f.displays(),1);
});
test('never cover a newly selected HDMI source or another native app',async()=>{
 for(const next of [{kind:'source',sourceId:'HDMI1'},{kind:'app',appId:'other'}]){
  const f=fixture([tv,next,next,next,next]);const r=await runAppSession(f.options);
  assert.equal(r.phase,'blocked');assert.equal(f.displays(),1);
 }
});
test('TV state alone is not activation or a successful return',async()=>{
 const f=fixture([tv,tv,tv,tv,tv]);
 const r=await runAppSession(f.options);assert.equal(r.phase,'blocked');assert.match(r.failure,/activation/);assert.equal(f.displays(),1);
});
test('cancellation while the native app runs does not reopen a display',async()=>{
 const f=fixture([tv,app]);f.options.native.waitReturn=async()=>{f.abort.abort();return null;};
 assert.equal((await runAppSession(f.options)).phase,'stopped');assert.equal(f.displays(),1);
});
test('duplicate identities and control characters are not a native catalogue',async()=>{
 for(const entries of [[{appId:'42',appName:'Plex'},{appId:'42',appName:'Different'}],[{appId:'42',appName:'Plex\nInjected'}]]){
  const f=fixture([],{catalogue:async()=>entries});
  assert.equal((await runAppSession(f.options)).phase,'blocked');assert.equal(f.displays(),0);
 }
});
