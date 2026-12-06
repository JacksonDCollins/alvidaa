'use strict';
const http=require('node:http');
const fs=require('node:fs');
const path=require('node:path');
async function serve(tv,port=8778) {
  const page=fs.readFileSync(path.join(__dirname,'index.html'));
  const server=http.createServer(async(req,res)=>{
    const origin=`http://127.0.0.1:${server.address().port}`;
    res.setHeader('Cache-Control','no-store');
    res.setHeader('X-Content-Type-Options','nosniff');
    res.setHeader('Content-Security-Policy',"default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; connect-src 'self'; img-src 'self'; frame-ancestors 'none'");
    if(req.headers.host!==`127.0.0.1:${server.address().port}`||
      (req.headers.origin&&req.headers.origin!==origin)){res.writeHead(403);res.end();return;}
    try {
      if(req.method==='GET'&&req.url==='/'){res.setHeader('Content-Type','text/html; charset=utf-8');res.end(page);return;}
      if(req.method==='GET'&&req.url==='/state'){res.setHeader('Content-Type','application/json');res.end(JSON.stringify(tv.snapshot()));return;}
      if(req.method==='GET'&&req.url?.split('?')[0]==='/frame.bmp'){
        const query=new URLSearchParams(req.url.split('?')[1]||''),requested=query.get('n');
        if(requested!==null&&(!/^\d+$/.test(requested)||Number(requested)!==tv.frames)){res.writeHead(409);res.end();return;}
        if(!fs.existsSync(tv.image)){res.writeHead(404);res.end();return;}
        res.setHeader('Content-Type','image/bmp');res.end(fs.readFileSync(tv.image));return;
      }
      if(req.method==='POST'&&req.url==='/input'&&req.headers['content-type']==='application/json'){
        let body='';for await(const chunk of req){body+=chunk;if(body.length>1024)throw new Error('input too large');}
        const command=JSON.parse(body);
        if(command.pointer){
          if(command.frame!==tv.frames||typeof command.pointer.activate!=='boolean')throw new Error('stale or invalid pointer frame');
          tv.pointer(command.pointer.x,command.pointer.y,command.pointer.activate);
        }else if(command.key==='return')tv.returnFromApp();else tv.key(command.key,command.action||'tap');
        res.setHeader('Content-Type','application/json');res.end('{"ok":true}');return;
      }
      res.writeHead(404);res.end();
    }catch(error){res.writeHead(400,{'Content-Type':'application/json'});res.end(JSON.stringify({error:error.message}));}
  });
  server.requestTimeout=5000;server.headersTimeout=5000;
  await new Promise((resolve,reject)=>{server.once('error',reject);server.listen(port,'127.0.0.1',resolve);});
  return server;
}
module.exports={serve};
