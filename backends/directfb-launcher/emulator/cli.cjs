#!/usr/bin/env node
'use strict';
const {TVEmulator}=require('./tv.cjs');
const {serve}=require('./server.cjs');
const path=require('node:path'),os=require('node:os');
async function main(args) {
  let port=8778,fault='none',fmtv=true,alvidaa=false,assets,catalog,artRoot,network=false,customState=false;
  let stateDirectory=path.join(process.env.XDG_STATE_HOME||path.join(os.homedir(),'.local/state'),'alvidaa/fmtv');
  for(let i=0;i<args.length;i++) {
    if(args[i]==='--port')port=Number(args[++i]);
    else if(args[i]==='--fault')fault=args[++i];
    else if(args[i]==='--legacy'){fmtv=false;alvidaa=false;}
    else if(args[i]==='--alvidaa'){alvidaa=true;fmtv=false;}
    else if(args[i]==='--assets')assets=args[++i];
    else if(args[i]==='--catalog')catalog=args[++i];
    else if(args[i]==='--art-root')artRoot=args[++i];
    else if(args[i]==='--state'){stateDirectory=args[++i];customState=true;}
    else if(args[i]==='--feeds')network=true;
    else throw new Error('Usage: node emulator/cli.cjs [--port 8778] [--fault NAME] [--legacy | --alvidaa] [--assets DIRECTORY] [--state DIRECTORY] [--catalog FILE] [--art-root DIRECTORY] [--feeds]');
  }
  if(!Number.isInteger(port)||port<0||port>65535)throw new Error('Invalid port');
  if(alvidaa&&!customState)stateDirectory=path.join(process.env.XDG_STATE_HOME||path.join(os.homedir(),'.local/state'),'alvidaa/native');
  if((catalog||artRoot)&&!alvidaa)throw new Error('Catalog import requires --alvidaa');
  const tv=new TVEmulator({fault,fmtv,alvidaa,assets,stateDirectory,catalog,artRoot,network});let server;
  try {server=await serve(tv,port);}catch(error){await tv.close();throw error;}
  tv.start().catch(error=>process.stderr.write(`${error.message}\n`));
  process.stdout.write(`Software TV: http://127.0.0.1:${server.address().port}\n`);
  process.stdout.write('Real C launcher + simulated P1015 services + Plex stand-in. No TV access. Ctrl-C cleans up.\n');
  let closing=false;
  const stop=async()=>{if(closing)return;closing=true;server.close();server.closeAllConnections();await tv.close();};
  process.once('SIGINT',stop);process.once('SIGTERM',stop);
}
if(require.main===module)main(process.argv.slice(2)).catch(error=>{process.stderr.write(`${error.message}\n`);process.exitCode=1;});
module.exports={main};
