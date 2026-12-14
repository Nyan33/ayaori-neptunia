// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_support.hpp"
#include <cstring>
using namespace demo;
int main(){
    Engine e;
    check(!e.prepare(7999)&&!e.prepare(192001),"invalid rate");
    for(int rate:{8000,44100,48000,96000,192000}){
        check(e.prepare(rate),"prepare");
        int delay=int(e.latencyFrames());
        auto x=tone(rate,214,.14);auto y=run(e,x);
        check(std::all_of(y.begin(),y.begin()+delay*2,[](float a){return a==0;}),"pre-roll");
        check(std::equal(y.begin()+delay*2,y.end(),x.begin()),"dry exact");
        Audio tail(delay*2);
        e.process(nullptr,tail.data(),delay);
        check(std::equal(tail.begin(),tail.end(),x.end()-delay*2),"flush");
        e.reset();
        auto inplace=x;
        e.process(inplace.data(),inplace.data(),33);
        e.panic();
        e.process(inplace.data()+66,inplace.data()+66,uint32_t(x.size()/2-33));
        check(inplace==y,"in-place after reset and panic");
        std::printf("rate=%d delay=%d exact stereo + flush; state=%zu\n",rate,delay,e.storageBytes());
    }
}
