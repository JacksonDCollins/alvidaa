// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
namespace native_settings {
struct Control { const char* label; const char* key; unsigned group; int minimum,maximum; bool toggle; };
// Explicit SDK contracts; model metadata cannot add writable controls.
static const Control controls[]={
 {"Volume","kilby.sl2.i32.sound.main.volume",0,0,100,false},
 {"Mute","kilby.sl2.i32.sound.main.mute",0,0,1,true},
 {"Balance","kilby.sl2.i32.sound.main.balance",0,-50,50,false},
 {"Headphone volume","kilby.sl2.i32.sound.headphone.volume",0,0,100,false},
 {"Lip sync","kilby.sl2.i32.sound.lipsync",0,0,10,false},
 {"Backlight","kilby.sl2.i32.video.backlight",1,0,100,false},
 {"Brightness","kilby.sl2.i32.video.brightness",1,0,100,false},
 {"Contrast","kilby.sl2.i32.video.contrast",1,0,100,false},
 {"Sharpness","kilby.sl2.i32.video.sharpness",1,0,100,false}
};
static const size_t count=sizeof(controls)/sizeof(controls[0]);
inline const char* group(unsigned id){return id==0?"Sound":"Picture";}
inline bool next(unsigned id,int current,int minimum,int maximum,int direction,int& value){
 if(id>=count||(direction!=-1&&direction!=1))return false;
 const Control& c=controls[id];
 if(minimum<c.minimum||maximum>c.maximum||minimum>maximum||current<minimum||current>maximum)return false;
 value=c.toggle?(current?0:1):current+direction;
 if(value<minimum)value=minimum;
 if(value>maximum)value=maximum;
 return value>=minimum&&value<=maximum;
}
}
