'use strict';
// Native layout of the pinned Free My TV 1920x1080 stage. MIT upstream
// attribution: ./LICENSE. Rectangles/text/images are rasterized by raster.c.
const { brand } = require('./shelf.cjs');
function encode(commands,revision=0) {
  if (!Array.isArray(commands) || commands.length > 512) throw new Error('scene operation limit');
  if(!Number.isInteger(revision)||revision<0||revision>0xffffffff)throw new Error('invalid scene revision');
  const header = Buffer.alloc(16); header.write('FMTV2'); header.writeUInt32LE(commands.length, 8);header.writeUInt32LE(revision,12);
  const chunks = [header]; let bytes = 16;
  for (const c of commands) {
    if(c.op===8&&(!Number.isInteger(c.bottom)||c.bottom<0||c.bottom>0xffffffff))throw Error('invalid gradient');
    const text = c.op===8?Buffer.alloc(4):Buffer.from(c.text || '', 'utf8');
    if(c.op===8)text.writeUInt32LE(c.bottom);
    if (text.length > 2048 || (c.op!==8&&text.includes(0))) throw new Error('scene string limit');
    const values = [c.op,c.x,c.y,c.w,c.h,c.color >>> 0,(c.size || 0) | ((c.weight || 0)<<16),text.length];
    if (values.some(v => !Number.isInteger(v) || v < 0 || v > 0xffffffff) || c.x+c.w>1920 || c.y+c.h>1080 || !c.w || !c.h) throw new Error('invalid scene geometry');
    const record = Buffer.alloc(32); values.forEach((v, i) => record.writeUInt32LE(v, i*4)); chunks.push(record, text); bytes += 32+text.length;
  }
  if (bytes > 131072) throw new Error('scene byte limit');
  return Buffer.concat(chunks);
}
function layout(ui, at = Date.now(), data = {}) {
  const v = ui.view(), tr = k => ui.locale.text(k), commands = [], hits = [];
  commands.push({op:4,x:0,y:0,w:1,h:1,color:0,size:0,text:ui.locale.locale});
  const minutes = new Date(at).getHours()*60+new Date(at).getMinutes();
  const time = (s, fallback) => { const d = s ? new Date(s) : null; return d && Number.isFinite(d.getTime()) ? d.getHours()*60+d.getMinutes() : fallback; };
  const dark = v.prefs.theme === 'dark' || (v.prefs.theme === 'auto' && (minutes<time(data.sunrise,360)||minutes>=time(data.sunset,1080)));
  const ink = dark ? 0xfff5f5f7 : 0xff1d1d1f, muted = dark ? 0xffababaf : 0xff6e6e73;
  const panel = dark ? 0xe522242c : 0xe5ffffff;
  const rect = (x,y,w,h,color,size=0) => { if(y>=0&&y+h<=1080)commands.push({op:1,x:Math.round(x),y:Math.round(y),w:Math.round(w),h:Math.round(h),color,size}); };
  const gradient=(x,y,w,h,color,bottom,size=0)=>{const before=commands.length;rect(x,y,w,h,color,size);if(commands.length>before){const c=commands[before];c.op=8;c.bottom=bottom;}};
  const text = (s,x,y,w,size=30,color=ink,h=Math.ceil(size*1.35)) => { if(y>=0&&y+h<=1080)commands.push({op:2,x:Math.round(x),y:Math.round(y),w:Math.round(w),h:Math.round(h),color,size,weight:size>=100?200:size>=31?600:400,text:String(s ?? '').slice(0,500)}); };
  const aligned=(s,x,y,w,size,color,align=6,weight=500)=>{const before=commands.length;text(String(s??'').replace(/\n/g,' '),x,y,w,size,color);if(commands.length>before){commands[before].op=align;commands[before].weight=weight;}};
  const image = (key,x,y,w,h,color=0) => { if(typeof key==='string'&&/^[\w-]{1,80}$/.test(key)&&y>=0&&y+h<=1080)commands.push({op:3,x:Math.round(x),y:Math.round(y),w:Math.round(w),h:Math.round(h),color,size:key.startsWith('photo_')?256+(w<1800?18:0):0,text:key}); };
  const hit = (zone,index,x,y,w,h) => hits.push({zone,index,x,y,w,h});
  const focus = (zone,index,x,y,w,h) => { if(v.zone===zone&&v.index===index)rect(x-5,y-5,w+10,h+10,0xffffffff,22); };
  if(v.saver){
    const cards=v.saverPhotos??(data.showcase||v.cards).filter(p=>p.imageKey&&ui.apps.some(a=>a.id===p.appId));
    const elapsed=Math.max(0,at-v.saverAt),cycle=Math.floor(elapsed/12000),age=elapsed%12000;
    const index=v.saverIndex+cycle,card=cards.length?cards[index%cards.length]:null;
    rect(0,0,1920,1080,0xff000000);
    const photo=(item,age,opacity)=>{if(!item?.imageKey||!/^photo_[\w-]{1,74}$/.test(item.imageKey))return;
      const progress=Math.min(1,age/24000),zoom=Math.round(progress*80),pan=Math.round(50+progress*20);
      commands.push({op:5,x:0,y:0,w:1920,h:1080,color:Math.round(opacity*255),size:256|(zoom<<16)|(pan<<24),text:item.imageKey});
    };
    if(card){
      if(cycle>0)photo(cards[(index-1)%cards.length],age+12000,1);
      const fade=Math.min(1,age/2400);photo(card,age,fade*fade*(3-2*fade));
    }
    gradient(0,560,1920,520,0x00000000,0x8c000000);
    const date=ui.locale.date('format|EEEE, MMMM d',at),height=card?316:262,y=990-height;
    const width=Math.min(1760,Math.max(650,date.length*19+92,card?card.title.length*15+92:0));
    gradient(80,y,width,height,0x38ffffff,0x1affffff,46);
    text(ui.locale.date('format|h:mm',at),126,y+26,width-92,150,0xffffffff);commands[commands.length-1].weight=300;
    text(date,126,y+186,width-92,34,0xd1ffffff);
    if(card)text(card.title,126,y+250,width-92,26,0xa6ffffff);
    return {commands,hits,dark};
  }
  gradient(0,0,1920,1080,dark?0xff1c1c1e:0xfff5f5f7,dark?0xff0b0b0d:0xffe2e2e7);
  image(data.backdropKey,0,0,1920,1080); if(data.backdropKey)rect(0,0,1920,1080,dark?0xc70b0b0d:0xbdf5f5f7);
  const drawer=v.zone==='drawer';
  if(!drawer){
    text(tr('For You'),76,45,1200,76);
    let tx=54;v.tabs.forEach((label,i)=>{const w=Math.max(150,Math.min(290,52+label.length*18));if(v.zone==='top'&&v.index===i)rect(tx,158,w,68,0xffffffff,34);text(label,tx+26,170,w-40,30,v.zone==='top'&&v.index===i?0xff1d1d1f:(v.tab===i?ink:muted));hit('top',i,tx,158,w,68);tx+=w+4;});
    ['live_tv','hdmi','settings'].forEach((name,i)=>{const x=1560+i*100;rect(x,69,68,68,v.zone==='top'&&v.index===i+3?0xffffffff:panel,34);image('symbol_'+name,x+20,89,28,28,ink);hit('top',i+3,x,69,68,68);});
    if(v.zone==='top'&&v.index>=3)text(tr(['Live TV','Inputs','Home Settings'][v.index-3]),1450,160,390,24);
    if(v.cards.length){v.cards.slice(0,3).forEach((card,i)=>{const [x,w]=[[80,1040],[1160,320],[1520,320]][i];focus('cards',i,x,262,w,442);rect(x,262,w,442,dark?0xff28282c:0xffdadadf,18);image(card.imageKey,x,262,w,442);text(card.title,x,726,w,31);if(i===0)text(card.meta,x,768,w,25,muted);hit('cards',i,x,262,w,442);});}
    else {text(ui.locale.date('format|h:mm',at),76,300,1750,176);text(ui.locale.date('format|EEEE, MMMM d',at),80,494,1650,40,muted);if(data.error)text(tr(data.error),80,550,1500,25,muted);}
    if(v.prefs.quotes)text((data.quotes||[]).filter(q=>v.prefs.coins[q.index]).map(q=>q.symbol+' '+q.price).join('    '),1050,180,790,21,muted);
  }
  const count=Math.min(8,v.shelf.length), start=v.shelfFirst;
  const tw=Math.min(126*16/9,(1760-Math.max(0,count-1)*48)/Math.max(1,count)),th=tw*9/16;
  const width=count*tw+Math.max(0,count-1)*48,left=(1920-width)/2,sy=980-th-(drawer?560:0);
  if(count)gradient(left-40,sy-40,width+80,th+80,dark?0xb8222226:0x9effffff,dark?0x99111113:0x66ffffff,40);
  v.shelf.slice(start,start+8).forEach((app,i)=>{
    const chosen=v.zone==='shelf'&&v.index===i+start,scale=chosen?1.2:1,b=brand(app);
    const w=tw*scale,h=th*scale,x=left+i*(tw+48)-(w-tw)/2,y=sy-(h-th)/2;
    gradient(x,y,w,h,b?parseInt('ff'+b.colors[0].slice(1),16):0xff2a2a2e,b?parseInt('ff'+b.colors[1].slice(1),16):0xff161618,Math.round(22*scale));
    if(app.iconKey)image(app.iconKey,x+w*.12,y+h*.19,w*.76,h*.62);
    else {const size=Math.max(18,Math.min(30,Math.floor(tw*.8/(Math.max(4,app.title.length)*.56))))*scale;
      aligned(app.title,x+w*.08,y+(h-size*1.35)/2,w*.84,size,0xffffffff,6,700);
    }
    hit('shelf',i+start,x,y,w,h);
  });
  if(start>0)aligned('‹',left-32,sy+(th-40)/2,24,32,muted);
  if(start+count<v.shelf.length)aligned('›',left+width+8,sy+(th-40)/2,24,32,muted);
  if(drawer){
    const showQuotes=v.prefs.quotes&&v.prefs.coins.slice(0,ui.currency==='BRL'?4:3).some(Boolean);
    const start=Math.max(0,v.index-7),items=v.drawer.slice(start,start+8),inputs=items.filter(d=>d.type==='input').length;
    const groups=inputs&&inputs<items.length?2:1;
    const w=Math.min(230,(1760-Math.max(0,items.length-groups)*18-(groups-1)*56)/items.length);
    let x=80;
    items.forEach((item,i)=>{const index=start+i;
      if(i===inputs&&inputs>0)x+=38;
      if(i===0||i===inputs)text(tr(item.type==='input'?'Inputs':'Shortcuts'),x+4,500,w+100,25,muted);
      const off=item.type==='input'&&!item.connected,color=off?(dark?0x66ffffff:0x66000000):ink;
      focus('drawer',index,x,550,w,130);rect(x,550,w,130,panel,24);
      const symbol=item.type==='input'?(item.key==='live'?'live_tv':'hdmi'):({apps:'apps',settings:'settings',tv:'tv_settings'}[item.type]);
      image('symbol_'+symbol,x+(w-44)/2,568,44,44,color);
      aligned(item.title,x+12,625,w-24,24,color);hit('drawer',index,x,550,w,130);x+=w+18;
    });
    if(v.prefs.weather){
      rect(80,730,showQuotes?1080:1760,290,panel,28);text(data.city||tr('Weather'),110,750,900,27);
      text(data.weather?.temperature||tr('No weather data right now.'),110,805,data.weather?290:960,data.weather?64:27);
      if(data.weather){
        image('symbol_'+data.weather.symbol,410,805,64,64,ink);
        text(data.weather.condition,110,890,430,25);text(data.weather.range,110,924,430,23,muted);
        [['Sunrise {time}',data.sunrise],['Sunset {time}',data.sunset]].forEach(([key,time],i)=>{if(time&&Number.isFinite(new Date(time).getTime()))text(ui.locale.format(key,{time:ui.locale.date('format|h:mm a',time)}),110,957+i*28,430,19,muted);});
        (data.weather.hours||[]).slice(0,6).forEach((hour,i)=>{const x=550+i*96;text(hour.time,x,811,90,20,muted);image('symbol_'+hour.symbol,x+20,851,36,36,ink);text(hour.temperature,x,908,90,24);});
        text(data.weather.stale,550,975,570,19,muted);
      }
    }
    if(showQuotes){const x=v.prefs.weather?1200:80,w=v.prefs.weather?640:1760;rect(x,730,w,290,panel,28);text(tr('Crypto'),x+30,750,w-60,27);const qs=(data.quotes||[]).filter(q=>v.prefs.coins[q.index]);if(!qs.length)text(tr('No quotes right now.'),x+30,820,w-60,25,muted);qs.forEach((q,i)=>{text(q.name,x+30,805+i*45,w*.36,24);aligned(q.price,x+w*.38,805+i*45,w*.36,24,ink,7);aligned(q.change,x+w*.77,805+i*45,w*.18,24,/^[-−]/.test(q.change)?0xffe86a75:/^\+/.test(q.change)?0xff3fd69b:muted,7);});}
  }
  if(['apps','settings','edit','language'].includes(v.zone)){
    rect(0,0,1920,1080,0xaa000000);hits.length=0;
    if(v.zone==='apps'){
      gradient(80,80,1760,920,0xf522242c,0xf712141a,40);text(tr('All Apps'),125,110,1600,48,0xffffffff);
      const startRow=Math.max(0,Math.floor(v.index/5)-2);
      v.apps.slice(startRow*5,startRow*5+15).forEach((app,i)=>{const x=125+i%5*335,y=220+Math.floor(i/5)*235,index=startRow*5+i,b=brand(app);focus('apps',index,x,y,300,195);gradient(x,y,300,195,b?parseInt('ff'+b.colors[0].slice(1),16):0xff2a2a2e,b?parseInt('ff'+b.colors[1].slice(1),16):0xff161618,24);image(app.iconKey,x+100,y+25,100,90);aligned(app.title,x+18,y+(app.iconKey?135:76),264,app.iconKey?25:30,0xffffffff,6,700);hit('apps',index,x,y,300,195);});
      if(!v.apps.length)text(tr('No apps'),125,260,1600,30,0xaaffffff);
    } else {
      const title={settings:'Home Settings',edit:'Shelf',language:'Language'}[v.zone];
      gradient(560,150,800,780,0xf522242c,0xf712141a,40);text(tr(title),600,180,700,38,0xffffffff);
      const rows=v.zone==='settings'?v.settings:v.zone==='language'?v.languages:v.edit;
      const start=Math.max(0,Math.min(rows.length-7,v.index-5));
      rows.slice(start,start+7).forEach((row,i)=>{const index=start+i,y=260+i*78,selected=index===v.index;rect(590,y,740,70,selected?0x21ffffff:0x00303030,20);
        const color=row.disabled?0x66ffffff:0xffffffff;
        text(row.label||row.name||row.title,614,y+15,460,30,color);commands[commands.length-1].weight=600;
        let value=row.value??'';
        if(typeof row.toggle==='boolean'){rect(1228,y+13,78,44,row.toggle?0xff3fd69b:0xff3a3d45,22);rect(row.toggle?1266:1232,y+17,36,36,0xffffffff,18);}
        if(v.zone==='edit'){const position=v.shelf.findIndex(a=>a.id===row.id);value=position<0?tr('shelf|Off'):'#'+(position+1);}
        if(v.zone==='language')value=(v.prefs.language==='auto'?row.code==='auto':row.code===ui.locale.language)?'✓':'';
        aligned(value,1080,y+15,228,30,color,7);hit(v.zone,index,590,y,740,74);
      });
      if(v.zone==='edit')text(tr('OK adds or removes an app. ← → change the order.'),600,852,700,22,0xffb0b0b4);
      if(v.zone==='settings')text(tr('OK or the arrows change the value.'),600,852,700,22,0xffb0b0b4);
    }
  }
  if(v.notice){rect(320,980,1280,70,0xf022242c,25);text(v.notice,350,997,1220,27,0xffffffff);}
  return {commands,hits,dark};
}
module.exports={encode,layout};
