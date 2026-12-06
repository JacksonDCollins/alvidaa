'use strict';
const {spawn}=require('node:child_process');
const {createInterface}=require('node:readline');

// Transport only: lifecycle decisions live in native_session.hpp, not JS.
async function runNativeSession({binary,native,runDisplay,signal,emit,launchTimeoutMs}) {
  const child=spawn(binary,[String(launchTimeoutMs)],{stdio:['pipe','pipe','pipe']});
  const abort=new AbortController();const displays=new Set();let prepareReply=null,ticket=null,statePending=false;
  let failed=false,terminal=false,stderr='';
  const send=text=>{if(!child.stdin.destroyed&&!terminal)child.stdin.write(text+'\n');};
  const cancel=()=>send('cancel');signal.addEventListener('abort',cancel,{once:true});
  child.stdin.on('error',()=>{});child.stderr.on('data',data=>{stderr=(stderr+data).slice(-2048);});
  const work=fn=>Promise.resolve().then(()=>{
    if(!signal.aborted&&!abort.signal.aborted)return fn();
  }).catch(error=>{
    if(!abort.signal.aborted&&!signal.aborted){failed=true;emit({phase:'blocked',failure:error.message});send('cancel');}
  });
  const displayWork=fn=>{
    const promise=work(fn);displays.add(promise);
    promise.finally(()=>displays.delete(promise));
  };
  const input=createInterface({input:child.stdout});
  input.on('line',line=>{
    let m;try{m=JSON.parse(line);}catch{failed=true;send('cancel');return;}
    const g=m.generation;
    if(m.action==='phase'){if(!(failed&&m.detail==='stopped'))emit({phase:m.detail,generation:g,controller:'native-cpp'});}
    else if(m.action==='failure'){failed=true;emit({phase:'blocked',generation:g,failure:m.detail});}
    else if(m.action==='display'){
      if(displays.size>0)return;
      displayWork(async()=>{
        const result=await runDisplay({signal:abort.signal,prepare:appId=>new Promise((resolve,reject)=>{
          prepareReply={resolve,reject};send(`select ${appId}`);
        })});
        const done=result?.status?.done;
        send(`release ${g} ${Number(done?.cleanup===true&&done.result===0)}`);
      });
    }
    else if(m.action==='prepare')work(async()=>{
      try{ticket=await native.prepare(m.detail);send(`admit ${g} 1`);}
      catch{ticket=null;send(`admit ${g} 0`);}
    });
    else if(m.action==='refused'){
      const reply=prepareReply;prepareReply=null;
      emit({phase:'launcher',event:'refused',generation:g,appId:m.detail});
      if(reply)reply.reject(new Error('admission denied'));
    }
    else if(m.action==='close-display'){
      const reply=prepareReply;prepareReply=null;
      if(!reply){failed=true;send('cancel');return;}
      if(m.detail==='approved')reply.resolve(ticket);else reply.reject(new Error('admission denied'));
    }
    else if(m.action==='launch')work(async()=>send(`launch ${g} ${Number(await native.launch(ticket)===true)}`));
    else if(m.action==='state'&&!statePending){statePending=true;work(async()=>{
      try {const s=await native.state();send(`state ${g} ${s.kind==='app'?s.appId:'none'} ${s.revision} ${Number(s.fresh===true)}`);}
      finally {statePending=false;}
    });}
    else if(m.action==='wait-return')work(async()=>{
      const r=await native.waitReturn({signal:abort.signal});
      const owned=r?.fresh===true&&r.kind==='return'&&r.source==='owned-app-exit-route';
      send(`return ${r?.generation} ${r?.appId||'none'} ${r?.sequence} ${Number(owned)}`);
    });
  });
  const completion=new Promise(resolve=>{
    child.on('error',error=>{failed=true;emit({phase:'blocked',failure:error.message});});
    child.on('close',(code,exitSignal)=>{
      terminal=true;input.close();abort.abort();signal.removeEventListener('abort',cancel);
      if(prepareReply){prepareReply.reject(new Error('native controller stopped'));prepareReply=null;}
      if((code!==0||exitSignal)&&!failed){failed=true;emit({phase:'blocked',failure:stderr||'native controller exited'});}
      resolve();
    });
  });
  work(async()=>{await native.catalogue();send('start 1');if(signal.aborted)cancel();});
  if(signal.aborted)cancel();
  await completion;for(const display of displays)await display;
  return {phase:failed?'blocked':'stopped'};
}
module.exports={runNativeSession};
