#include "select_set.h"
#include <rex/kernel/xam/wsa_wait_rule.h>
#include <array>
#include <cstdio>
#include <cstdlib>
using namespace rex::kernel::xam;
namespace w = rex::kernel::xam::wsa_wait;
int pass=0;
void check(bool ok,const char* name) {
    if(!ok){std::fprintf(stderr,"FAIL %s\n",name);std::exit(1);}
    ++pass;std::printf("PASS %s\n",name);
}
int main(){
    unsigned seen=0;
    auto at=[](unsigned i){return i+1;};
    auto take=[&](unsigned i,unsigned h){++seen;return h==i+1;};
    check(LoadSelectSet(0,at,take)==0 && seen==0,"empty guest set does not access storage");
    check(LoadSelectSet(1000,at,take)==64 && seen==64,"guest count clamps to 64");
    seen=0;
    check(LoadSelectSet(64,[](unsigned i){return i==3?kSelectNoSocket:i+1;},take)==3 && seen==3,
          "INVALID_SOCKET sentinel terminates load");
    seen=0;
    check(LoadSelectSet(5,at,[&](unsigned i,unsigned){++seen;return i!=2;})==-1 && seen==3,
          "invalid handle fails whole load");
    check(SelectOfNothing(0,0,0) && !SelectOfNothing(1,0,0) &&
          !SelectOfNothing(0,1,0) && !SelectOfNothing(0,0,1),"all empty vs active sets");
    check(w::NtWaitType(1)==0 && w::NtWaitType(0)==1,"wait all and wait any");
    check(w::SliceMs(true,0)==10 && w::SliceMs(false,3)==3 && w::SliceMs(false,24)==10,
          "bounded wait slices in milliseconds");
    uint32_t left=13;
    auto a=w::OnStatus(w::kStatusTimeout,false,left,10);
    check(!a.done && left==3,"finite timeout budget decremented");
    a=w::OnStatus(w::kStatusTimeout,false,left,3);
    check(a.done && a.value==w::kWaitTimeout && left==0,"finite timeout returns WSA_WAIT_TIMEOUT");
    left=0;
    a=w::OnStatus(w::kStatusTimeout,true,left,10);
    check(!a.done && left==0,"infinite wait remains pending without underflow");
    a=w::OnStatus(5,false,left,0);
    check(a.done && !a.failed && a.value==5,"event index returned");
    a=w::OnStatus(w::kStatusUserApc,false,left,0);
    check(a.done && a.value==w::kWaitIoCompletion,"APC completion");
    a=w::OnStatus(0xc0000008,false,left,0);
    check(a.done && a.failed && a.value==w::kWaitFailed,"failed NT status mapped");
    std::printf("%d/13 helper cases passed; not guest export execution\n",pass);
}
