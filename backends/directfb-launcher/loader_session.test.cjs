'use strict';
const test=require('node:test'),assert=require('node:assert/strict');
const {EventEmitter}=require('node:events');const {PassThrough}=require('node:stream');
const {startLoaderSession}=require('./loader_session.cjs');const {statusProtocol}=require('./protocol.cjs');
test('unlimited loader requires interactive opt-in and still accepts cancellation',async t=>{
 t.mock.timers.enable({apis:['setTimeout']});
 const child=new EventEmitter();child.pid=12345;child.stdout=new PassThrough();child.stderr=new PassThrough();child.stdio=[null,child.stdout,child.stderr,new PassThrough(),new PassThrough()];const signals=[];child.kill=s=>{signals.push(s);return true;};
 const options={file:'/app',launcherFile:'/loader',executableHash:'a'.repeat(64),launcherHash:'b'.repeat(64),durationMs:0,env:{},arm:async()=>{},record:async()=>{},inspect:()=>({pid:12345,startTime:'42',uid:0,sha256:'a'.repeat(64)})};
 await assert.rejects(startLoaderSession(options,()=>child));
 let executed=false;options.inspect=()=>{assert.ok(executed,'must not inspect pre-exec child');return {pid:12345,startTime:'42',uid:0,sha256:'a'.repeat(64)};};
 const session=await startLoaderSession({...options,interactiveSession:true},()=>{queueMicrotask(()=>{executed=true;child.emit('spawn');});return child;});
 t.mock.timers.tick(7200000);assert.deepEqual(signals,[]);assert.equal(session.state().alive,true);
 await session.stop();assert.deepEqual(signals,['SIGTERM']);child.emit('exit',0,null);child.emit('close',0,null);await session.finished;
});
test('unlimited protocol accepts long elapsed time but still requires clean completion',()=>{
 const p=statusProtocol(0);p.feed(Buffer.from('FRAME 1\nDONE 0 1 10000000000 1\n'),0);p.end();assert.ok(p.successful());
 const bad=statusProtocol(0);bad.feed(Buffer.from('FRAME 1\nDONE 0 1 10000000000 0\n'),0);bad.end();assert.equal(bad.successful(),false);
});
