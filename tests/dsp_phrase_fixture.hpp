// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp_voice.hpp"
namespace phrase {
using namespace demo;
inline constexpr int rate=48000;
inline constexpr int count=5;
inline constexpr int duration=15360,gap=2400;
inline constexpr int melody[count]{60,64,67,62,60};
inline constexpr double hz[count]{157.2,189.5,175.3,210.1,168.2};
inline constexpr int sequence[count]{0,2,1,3,4};
inline double target(int i){return 440.*std::exp2((melody[i]-69.)/12.);}
struct Take {
    Audio src;
    std::array<int,count> begin{};
    Take(){
        for(int i=0;i<count;i++){
            int length=i==count-1?duration+3840:duration;
            auto syllable=vowel(rate,sequence[i],hz[i],double(length)/rate,11.,36.);
            begin[i]=int(src.size()/2);src.insert(src.end(),syllable.begin(),syllable.end());
            src.resize(src.size()+2*gap);
        }
    }
    Audio run(float formant){
        Engine engine;check(engine.prepare(rate),"prepare");
        int delay=int(engine.latencyFrames());
        engine.setParameters({0,formant,1,16,24,false});
        Audio result(src.size()+2*delay);
        int start=0;
        auto until=[&](int limit){
            while(start<limit){
                int n=std::min(103,limit-start);
                engine.process(src.data()+start*2,result.data()+start*2,n);start+=n;
            }
        };
        for(int j=0;j<count;j++){
            engine.noteOn(j+1,float(melody[j]));
            int stop=j+1<count?begin[j+1]:int(src.size()/2);
            until(stop-gap);engine.noteOff(j+1);until(stop);
        }
        engine.process(nullptr,result.data()+start*2,delay);
        result.erase(result.begin(),result.begin()+2*delay);
        return result;
    }
    void verify(const Audio& x)const {
        for(int i=0;i<count;i++){
            auto at=double(begin[i])/rate+.073;
            double midiAmp=binLevel(x,rate,target(i),at,.171);
            double rawAmp=binLevel(x,rate,hz[i],at,.171);
            double strong=0,original=0;
            for(int j=1;j<=6;j++){
                strong=std::max(strong,binLevel(x,rate,j*target(i),at,.171));
                original=std::max(original,binLevel(src,rate,j*hz[i],at,.171));
            }
            std::printf("  %d: raw %.1f -> MIDI %d %.3f Hz; first %.5f, old %.5f, strong %.5f\n",i+1,hz[i],melody[i],target(i),midiAmp,rawAmp,strong);
            check(original>.007&&midiAmp>.005&&midiAmp>rawAmp*4&&strong>.013,"missing voice target");
        }
        double peak=0;for(auto v:x)peak=std::max(peak,std::abs(double(v)));
        check(peak<1.,"fixture clip");
    }
};
} // namespace phrase
