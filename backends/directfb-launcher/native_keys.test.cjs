'use strict';
const test=require('node:test');const assert=require('node:assert/strict');
const {createNativeKeyRoute}=require('./native_keys.js');
function dispatcher(){const listeners=[];return {listeners,addEventListener(fn,first){first?listeners.unshift(fn):listeners.push(fn);},removeEventListener(fn){const i=listeners.indexOf(fn);if(i>=0)listeners.splice(i,1);},dispatch(e){for(const fn of listeners)if(fn(e)===false)return false;return true;}};}
function fixture(send){
 const sent=[];let now=0;
 const key={KEYMAP:{HOME:36,LAUNCHER:547,EXIT:27,UP:38,DOWN:40,LEFT:37,RIGHT:39,ENTER:13,BACKSPACE:8},beforeKeydownDispatch:dispatcher(),beforeKeyupDispatch:dispatcher()};
 const route=createNativeKeyRoute(key,send||((m)=>{sent.push(m);return true;}),{now:()=>now});
 const event=(name,down=true,repeat=false)=>{const e={keyCode:key.KEYMAP[name]??name,repeat,returnValue:true,stopPropagation(){this.stopped=true;}};const accepted=(down?key.beforeKeydownDispatch:key.beforeKeyupDispatch).dispatch(e);return {accepted,e};};
 route.start();return {key,route,sent,event,time:n=>{now=n;},lease:(mode='native',revision=1)=>route.lease({mode,revision,ttlMs:1000})};
}
test('no interception until a fresh owned-session lease exists',()=>{const f=fixture();assert.equal(f.event('HOME').accepted,true);f.lease();assert.equal(f.event('HOME').accepted,false);});
test('native Home/Launcher/Exit are routed before default handling and native forwarding',()=>{
 for(const name of ['HOME','LAUNCHER','EXIT']){const f=fixture();let defaultCalls=0;f.key.beforeKeydownDispatch.addEventListener(()=>{defaultCalls++;});f.lease();const {accepted,e}=f.event(name);assert.equal(accepted,false);assert.equal(e.returnValue,false);assert.equal(e.stopped,true);assert.equal(defaultCalls,0);assert.deepEqual(f.sent,[{type:'return',key:name,down:true}]);}
});
test('native app arrows, OK and Back are not intercepted',()=>{const f=fixture();f.lease();for(const name of ['UP','DOWN','LEFT','RIGHT','ENTER','BACKSPACE'])assert.equal(f.event(name).accepted,true);assert.equal(f.sent.length,0);});
test('power, volume, inputs and media remain native even in launcher mode',()=>{const f=fixture();f.lease('launcher');for(const code of [400,411,412,413,505,424,425])assert.equal(f.event(code).accepted,true);assert.equal(f.sent.length,0);});
test('launcher navigation is delivered once, with matching release',()=>{const f=fixture();f.lease('launcher');f.event('RIGHT');f.event('RIGHT',true,true);f.event('RIGHT',false);assert.deepEqual(f.sent,[{type:'key',key:'RIGHT',down:true},{type:'key',key:'RIGHT',down:false}]);});
test('a held return key cannot repeatedly restore the launcher',()=>{const f=fixture();f.lease();f.event('HOME');f.lease('launcher',2);f.event('HOME',true,true);f.event('HOME',false);assert.deepEqual(f.sent,[{type:'return',key:'HOME',down:true},{type:'return',key:'HOME',down:false}]);});
test('unmatched repeats and releases are left native',()=>{const f=fixture();f.lease();assert.equal(f.event('HOME',false).accepted,true);assert.equal(f.event('HOME',true,true).accepted,true);assert.equal(f.sent.length,0);});
test('expired or disabled lease restores normal native routing',()=>{for(const expired of [true,false]){const f=fixture();f.lease();if(expired)f.time(1000);else f.lease('disabled',2);assert.equal(f.event('HOME').accepted,true);assert.equal(f.sent.length,0);}});
test('transport failure fails open and disables the route',()=>{for(const send of [()=>false,()=>{throw Error('disconnected');},()=>Promise.resolve(true)]){const f=fixture(send);f.lease();assert.equal(f.event('HOME').accepted,true);assert.equal(f.event('EXIT').accepted,true);}});
test('lease replay, unbounded lifetime, unknown mode and clock regression are rejected',()=>{const f=fixture();f.lease();assert.throws(()=>f.lease());for(const v of [{mode:'native',revision:2,ttlMs:3001},{mode:'unknown',revision:2,ttlMs:1000}])assert.throws(()=>f.route.lease(v));f.time(-1);assert.equal(f.event('HOME').accepted,true);assert.throws(()=>f.lease('native',2));});
test('stop removes only its own listeners and immediately releases routing',()=>{const f=fixture();const other=()=>true;f.key.beforeKeydownDispatch.addEventListener(other);f.lease();f.route.stop();assert.deepEqual(f.key.beforeKeydownDispatch.listeners,[other]);assert.deepEqual(f.key.beforeKeyupDispatch.listeners,[]);assert.equal(f.event('HOME').accepted,true);});
test('partial registration rolls back without leaving a key interceptor',()=>{const down=dispatcher(),up=dispatcher();up.addEventListener=()=>{throw Error('registration failed');};const key={KEYMAP:{HOME:36,LAUNCHER:547,EXIT:27,UP:38,DOWN:40,LEFT:37,RIGHT:39,ENTER:13,BACKSPACE:8},beforeKeydownDispatch:down,beforeKeyupDispatch:up};const route=createNativeKeyRoute(key,()=>true);assert.throws(()=>route.start());assert.equal(down.listeners.length,0);});
