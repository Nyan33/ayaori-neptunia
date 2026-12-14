// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
#include <random>
using namespace demo;
int main(){
    constexpr int rate=48000;
    Engine e;check(e.prepare(rate),"prepare");
    const int d=int(e.latencyFrames());
    e.setParameters({0,3,1,0,0,false});e.noteOn(1,67);
    auto src=vowel(rate,0,184.,.82);
    std::mt19937 rng(768);
    int h=8000,t=10400,click=23587;
    for(int i=0;i<3952;++i)src[i*2]=src[i*2+1]=0;
    for(int i=h;i<t;i++){
        auto value=.3f*(2*float(rng())/float(rng.max())-1);
        src[i*2]=src[i*2+1]=value;
    }
    src[2*click]=src[2*click+1]=.9f;
    auto out=run(e,src);
    int wrong=0,pre=0;
    for(int i=0;i<h;i++)if(i<3952&&out[(i+d)*2]!=0)++pre;
    for(int i=h;i<t;i++)if(out[(i+d)*2]!=src[2*i])wrong++;
    std::printf("pre-onset violations=%d; changed consonant samples=%d; click %.5f in / %.5f out\n",
                pre,wrong,src[2*click],out[2*(click+d)]);
    check(!pre,"pre-echo");
    check(!wrong,"consonant altered");
    check(std::abs(out[2*(click+d)]-src[2*click])<1.e-5,"transient altered");
}
