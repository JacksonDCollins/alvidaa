// SPDX-License-Identifier: MIT
#include "../native_session_protocol.hpp"
#include <time.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <poll.h>
#include <unistd.h>
static uint64_t now_ms(){timespec value={};if(clock_gettime(CLOCK_MONOTONIC,&value))_exit(125);return uint64_t(value.tv_sec)*1000+value.tv_nsec/1000000;}
static bool allow_emulator_route(const std::string& route){
    if(route=="42")return true;
    if(route.compare(0,7,"native_")!=0||route.size()<=7||route.size()>39)return false;
    for(size_t i=7;i<route.size();++i){
        char c=route[i];
        if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    }
    return true;
}
int main(int argc,char** argv){
    if(argc!=2)return 125;
    char* end=nullptr;unsigned long timeout=strtoul(argv[1],&end,10);
    if(!end||*end||timeout<10||timeout>60000)return 125;
    NativeSession session([](const char* action,unsigned generation,const char* detail){
        printf("{\"action\":\"%s\",\"generation\":%u,\"detail\":\"%s\"}\n",action,generation,detail);fflush(stdout);
    },timeout,allow_emulator_route);
    std::string line;uint64_t last=now_ms();const uint64_t start=last;
    while(!session.terminal()){
        pollfd fd={STDIN_FILENO,POLLIN,0};int ready=poll(&fd,1,20);
        if(ready<0){if(errno==EINTR)continue;session.fail("pipe-error");break;}
        if(ready>0){
            char bytes[256];ssize_t n=read(STDIN_FILENO,bytes,sizeof bytes);
            if(n<=0){session.cancel();break;}
            for(ssize_t i=0;i<n&&!session.terminal();++i){
                if(bytes[i]=='\n'){
                    if(!session_command(session,line,now_ms(),true))session.fail("invalid-protocol");
                    line.clear();
                }else if(line.size()<160)line+=bytes[i];else session.fail("oversized-command");
            }
        }
        uint64_t now=now_ms();if(session.state()==NativeSession::Idle&&now-start>=timeout)session.fail("startup-timeout");
        if(now-last>=20){session.tick(now);last=now;}
    }
    return session.state()==NativeSession::Stopped?0:126;
}
