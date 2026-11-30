'use strict';
const {localizer}=require('../../../tools/launcher-host/native-web-locale.cjs');
// Cardinal rules for the 25 pinned catalogues. Tested against the build host's
// ICU for integer, fractional and million-boundary values. Not a general Intl.
function cardinal(locale,value){
 const lang=String(locale).toLowerCase().split('-')[0],n=Math.abs(Number(value)),i=Math.floor(n),integer=Number.isInteger(n),m10=i%10,m100=i%100;
 if(!Number.isFinite(n))return 'other';
 if(['id','ja','ko','th','vi','zh'].includes(lang))return 'other';
 if(lang==='cs')return integer?(n===1?'one':n>=2&&n<=4?'few':'other'):'many';
 if(lang==='ru'||lang==='uk'){
  if(!integer)return 'other';
  if(m10===1&&m100!==11)return 'one';
  if(m10>=2&&m10<=4&&(m100<12||m100>14))return 'few';
  return 'many';
 }
 if(lang==='pl'){
  if(!integer)return 'other';if(n===1)return 'one';
  return m10>=2&&m10<=4&&(m100<12||m100>14)?'few':'many';
 }
 if(lang==='ro'){if(n===1)return 'one';return !integer||n===0||(m100>=1&&m100<=19)?'few':'other';}
 if(lang==='fr'||lang==='pt'){
  if(i===0||i===1)return 'one';
  return integer&&n!==0&&n%1000000===0?'many':'other';
 }
 if(lang==='es'||lang==='it'){if(n===1)return 'one';return integer&&n!==0&&n%1000000===0?'many':'other';}
 if(lang==='da')return n===1||(!integer&&(i===0||i===1))?'one':'other';
 if(lang==='hi')return i===0||n===1?'one':'other';
 return n===1?'one':'other';
}
function replaceOne(source,before,after){if(source.split(before).length!==2)throw new Error('Pinned localization hook changed');return source.replace(before,after);}
function adaptStrings(source){
 for(const [name,args,call] of [['name','d, loc, options','dateName(d, loc, options)'],['month','d, loc, withDay','month(d, loc, withDay)'],['dayPeriod','d, loc','period(d, loc)']]){
  const before='  function '+name+'('+args+') {';source=replaceOne(source,before,before+' return NativeLocale.'+call+';');
 }
 return source;
}
function prelude(tables){
 if(!tables||Buffer.byteLength(JSON.stringify(tables))>131072)throw new Error('Invalid native locale tables');
 return 'var NativeLocale=('+localizer.toString()+')('+JSON.stringify(tables)+');\n'+
  'var NativeCardinal=('+cardinal.toString()+'); var Intl={PluralRules:function(locale){this.select=function(n){return NativeCardinal(locale,n);};}};\n';
}
module.exports={cardinal,adaptStrings,prelude,replaceOne};
