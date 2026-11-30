// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "native_session.hpp"
#include <climits>
#include <sstream>

// Bounded, version-independent controller pipe protocol. Never parse vendor
// stdout as evidence. Firmware peers cannot start/select or attest local release.
// The app token is the selected route, not a catalogue tile ID: default "42",
// trusted app profiles "app:<runtimeId>", source adapters "source:<sourceId>".
// Parsing a token never authorizes it; NativeSession's trusted Allow does.
inline bool session_command(NativeSession& s,const std::string& line,uint64_t now,bool host=false) {
    if(line.size()>160)return false;
    s.tick(now);if(s.terminal())return false;
    std::istringstream in(line);std::string op,app,extra;in>>op;
    if(!host&&op=="release")return false;
    auto number=[&](uint64_t& value)->bool {
        std::string word;if(!(in>>word)||word.empty())return false;value=0;
        for(char c:word){if(c<'0'||c>'9'||value>(UINT64_MAX-unsigned(c-'0'))/10)return false;value=value*10+unsigned(c-'0');}
        return true;
    };
    auto end=[&]()->bool { return !(in>>extra); };
    uint64_t g=0,a=0,b=0;
    if(op=="cancel"&&end()){s.cancel();return true;}
    if(host&&op=="start"&&number(a)&&a<=1&&end()){s.start(a!=0);return true;}
    if(host&&op=="select"&&(in>>app)&&end()){s.select(app,now);return true;}
    if(!number(g)||g>UINT_MAX)return false;
    if((op=="admit"||op=="release"||op=="launch")&&number(a)&&a<=1&&end()) {
        if(op=="admit")s.admission(unsigned(g),a!=0,now);
        else if(op=="release")s.released(unsigned(g),a!=0,now);
        else s.launched(unsigned(g),a!=0,now);
        return true;
    }
    if((op=="state"||op=="return")&&(in>>app)&&number(a)&&number(b)&&b<=1&&end()) {
        if(op=="state")s.observation(unsigned(g),app,a,b!=0,now);
        else s.returned(unsigned(g),app,a,b!=0);
        return true;
    }
    return false;
}
