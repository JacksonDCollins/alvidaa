'use strict';
const assert=require('node:assert/strict');
// Dedicated fd5 records, never inferred from vendor stdout/stderr.
function statusProtocol(durationMs){
 let pending=Buffer.alloc(0),frames=0,done=null,closed=false,firstFrameAt=null;
 return {
  feed(chunk,now){
   assert.ok(!closed,'status after EOF');assert.ok(Buffer.isBuffer(chunk));
   assert.ok(pending.length+chunk.length<=65536,'status buffer exceeded');
   assert.ok([...chunk].every(c=>c===10||(c>=32&&c<=126)),'invalid status encoding');
   pending=Buffer.concat([pending,chunk]);
   while(pending.includes(10)){
    const end=pending.indexOf(10),line=pending.subarray(0,end).toString('ascii');pending=pending.subarray(end+1);
    assert.ok(!done,'status after completion');
    let match=line.match(/^FRAME ([1-9][0-9]{0,9})$/);
    if(match){assert.equal(Number(match[1]),frames+1,'frame sequence changed');++frames;assert.ok(durationMs===0||frames<=Math.ceil(durationMs/20)+2,'frame bound exceeded');if(firstFrameAt===null)firstFrameAt=now;continue;}
    match=line.match(/^DONE (-?[0-9]{1,10}) ([0-9]{1,10}) ([0-9]{1,16}) ([01])$/);
    assert.ok(match,'unknown status record');assert.equal(Number(match[2]),frames);
    done={result:Number(match[1]),frames,elapsedMs:Number(match[3]),cleanup:match[4]==='1'};
    assert.ok(Number.isSafeInteger(done.elapsedMs)&&(durationMs===0||done.elapsedMs<=durationMs+30000),'invalid elapsed duration');
   }
  },
  end(){assert.equal(pending.length,0,'truncated status');closed=true;},
  state:()=>({frames,done,closed,firstFrameAt}),
  successful:()=>closed&&frames>0&&done?.result===0&&done.cleanup
 };
}
module.exports={statusProtocol};
