'use strict';
const test=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const prefix=fs.readFileSync(__dirname+'/takeover.cjs','utf8').split('(async()=>{')[0];
function fixture(fmtv,available){const ctx={require:n=>n==='fs'?{readFileSync:()=>available===null?'missing':`MemAvailable: ${available} kB\n`}:require(n),console:{log(){}},process:{memoryUsage:()=>({rss:20*1024*1024}),resourceUsage:()=>({maxRSS:20480})}};vm.createContext(ctx);vm.runInContext(prefix.replace('__DATA__',JSON.stringify({fmtv}))+';globalThis.floor=preTakeoverKiB;globalThis.admit=admitMemory;',ctx);return ctx;}
test('only UI pre-takeover admission uses the calibrated reserve',()=>{assert.equal(fixture(true,0).floor,65536);assert.equal(fixture(false,0).floor,196608);});
test('admission rejects missing and below-floor memory at every phase',()=>{for(const floor of [65536,196608,300000]){for(const value of [null,0,floor-1])assert.throws(()=>fixture(true,value).admit('phase',floor),/memory floor/);assert.doesNotThrow(()=>fixture(true,floor).admit('phase',floor));}});
