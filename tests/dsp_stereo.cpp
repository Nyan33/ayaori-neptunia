// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
using namespace demo;
int main(){
    double worst=0;
    for(int rate:{8000,44100,48000,96000}){
        for(float ratio:{0.f,.42f,1.f,-1.f}){
            auto x=vowel(rate,3,155,.35,8);
            for(std::size_t i=0;i<x.size();i+=2)x[i+1]=x[i]*ratio;
            Engine left,right;check(left.prepare(rate)&&right.prepare(rate),"prepare");
            Parameters p{0,3,1,1,0,false};left.setParameters(p);right.setParameters(p);
            left.noteOn(1,60);right.noteOn(1,60);
            auto first=run(left,x);
            for(std::size_t i=0;i<x.size();i+=2)std::swap(x[i],x[i+1]);
            auto second=run(right,x);
            for(std::size_t i=0;i<x.size();i+=2){
                const auto e=std::max({std::abs(first[i]*ratio-first[i+1]),
                    std::abs(first[i]-second[i+1]),std::abs(first[i+1]-second[i])});
                worst=std::max(worst,double(e));
            }
            check(worst<2.e-4,"stereo image");
            check(binLevel(first,rate,261.625,.12,.17)>.008,"silent MIDI output");
        }
    }
    std::printf("16 channel tests plus swapped inputs: worst image error %.8f\n",worst);
    Engine a,b;check(a.prepare(48000)&&b.prepare(48000),"prepare");
    a.noteOn(1,63);b.noteOn(1,63);
    auto x=tone(48000,165,.32);
    Audio y(x.size());auto reference=run(a,x);
    b.process(x.data(),y.data(),4753);
    Engine storage;
    storage.swap(b);
    storage.process(x.data()+9506,y.data()+9506,uint32_t(x.size()/2-4753));
    check(y==reference,"swap disrupted DSP continuity");
    std::printf("Live state handoff at frame 4753: exact match\n");
}
