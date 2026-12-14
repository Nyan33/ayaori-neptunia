// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_support.hpp"
#include <random>
using namespace demo;
int main(){
    double worst=0;
    int tests=0;
    for(int rate:{8000,16000,22050,44100,48000,88200,96000,192000}){
        for(double f:{65.406,82.4,110.1,147.2,196.,233.08,329.63,493.88,659.22,880.,965.}){
            for(bool weak:{false,true}){
                if(weak&&f>650)continue;
                Engine e;check(e.prepare(rate),"prepare");
                auto in=tone(rate,f,.13,weak);
                (void)run(e,in);auto t=e.telemetry();
                const auto cents=1200*std::abs(std::log2(t.inputHz/f));
                if(!t.voiced||cents>4)std::printf("rate=%d actual=%g expected=%g weak=%d confidence=%g cents=%.2f\n",rate,t.inputHz,f,int(weak),t.confidence,cents);
                check(t.voiced&&cents<4,"pitch");
                worst=std::max(worst,cents);++tests;
            }
        }
    }
    std::printf("%d carrier and weak-fundamental checks, worst %.4f cents\n",tests,worst);
    for(int rate:{8000,44100,48000,192000}){
        Engine e;check(e.prepare(rate),"prepare");
        std::mt19937 rng(31u);
        for(int kind=0;kind<4;kind++){
            e.reset();auto x=tone(rate,200,.5);
            for(auto& n:x)n=kind==0?0:kind==1?.07f:kind==2?.4f*(float(rng())/float(rng.max())-.5f):n*.00002f;
            int voiced=0;
            for(int i=0;i<int(x.size()/2);i+=89){
                e.process(x.data()+2*i,x.data()+2*i,std::min(89,int(x.size()/2)-i));
                voiced+=e.telemetry().voiced;
            }
            check(!voiced,"spurious voiced frame");
        }
    }
    std::printf("Silence, DC, noise and floor passed at 4 rates\n");
}
