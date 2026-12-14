// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
using namespace demo;
int main(){
    constexpr int rate=48000;
    const double pitch=130.81278265;
    auto input=vowel(rate,0,pitch);
    for(float transpose:{0.f,3.f}){
        for(float envelope:{-5.f,0.f,5.f}){
            Engine e;check(e.prepare(rate),"prepare");
            e.setParameters({transpose,envelope,1,0,0,false});
            auto x=run(e,input);
            auto key=pitch*std::exp2(transpose/12.);
            auto scale=std::exp2(envelope/12.);
            double f1=resonance(x,rate,key,shape[0][0]*scale,180.);
            double f2=resonance(x,rate,key,shape[0][1]*scale,195.);
            double f3=resonance(x,rate,key,shape[0][2]*scale,230.);
            std::printf("Pitch %+g st, formant %+g st: F0 %.2f (%.4f), F1/2/3 %.1f / %.1f / %.1f Hz\n",
                        transpose,envelope,key,binLevel(x,rate,key),f1,f2,f3);
            check(binLevel(x,rate,key)>.008,"lost fundamental");
            check(std::abs(f1-shape[0][0]*scale)<key&&std::abs(f2-shape[0][1]*scale)<key&&
                  std::abs(f3-shape[0][2]*scale)<key,"resonances outside one harmonic");
        }
    }
}
