'use strict';
// Transport only: first line is the trusted SSH caller's trial script/module;
// later lines are bounded asset chunks. No second script is accepted.
let pending='',started=false,upload=null,ended=false,finished=false,interactive=false,navigationOnly=false,transportFailed=false,heartbeat=Date.now(),stopping=false;
process.stdin.setEncoding('utf8');
process.stdin.on('data',chunk=>{
 pending+=chunk;
 if(pending.length>(started?131072:5*1024*1024)){transportFailed=true;if(upload)upload.end();process.stdin.pause();return;}
 let at;
 while((at=pending.indexOf('\n'))>=0){
  const line=pending.slice(0,at);pending=pending.slice(at+1);
  try{
   const message=JSON.parse(line);
   if(!started){
    if(typeof message.script!=='string'||typeof message.upload!=='string'||message.upload.length>32768)throw Error('invalid bootstrap');
    interactive=message.interactive===true;navigationOnly=message.navigationOnly===true;
    if(interactive&&navigationOnly)throw Error('conflicting session controls');
    started=true;const m={exports:{}};new Function('require','module',message.upload)(require,m);upload=new m.exports.Upload();
    global.__fmtvHostGone=()=>navigationOnly?(ended||transportFailed):interactive?(ended||Date.now()-heartbeat>15000):ended&&!finished;
    global.__fmtvStopRequested=()=>stopping;
    global.__fmtvCaptureAck=()=>{throw Error('capture not requested');};
    global.__fmtvUpload=(directory,files,deadlineMs)=>{
     if(ended)throw Error('host disconnected before upload');
     const promise=upload.begin(directory,files,deadlineMs);console.log(JSON.stringify({stage:'ui-upload-ready'}));return promise;
    };
    const run=new Function('require',message.script);setImmediate(()=>{if(global.gc)global.gc();run(require);});
   }else if(finished&&navigationOnly){
    if(line.length>4096||message.type!=='capture-ack')throw Error('invalid capture control');
    global.__fmtvCaptureAck(message);
   }else if(finished&&interactive){
    if(Object.keys(message).length!==1||!['heartbeat','stop'].includes(message.type))throw Error('invalid session control');
    heartbeat=Date.now();if(message.type==='stop')stopping=true;
   }else{upload.accept(message);heartbeat=Date.now();if(message.type==='end')finished=true;}
  }catch(error){transportFailed=true;if(upload)upload.fail(error);console.log(JSON.stringify({stage:'upload-error',message:error.message}));process.stdin.pause();process.exitCode=1;}
 }
});
process.stdin.on('end',()=>{ended=true;if(upload)upload.end();});
process.stdout.on('error',()=>{if(upload)upload.end();process.exit(1);});
