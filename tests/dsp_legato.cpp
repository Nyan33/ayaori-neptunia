// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
using namespace demo;
namespace {
double measure(const Audio& x,int rate,double target,double at,double window){
    double lo=target-12,hi=target+12;
    for(int i=0;i<20;i++){
        double q=.3333333333*(hi-lo);
        if(binLevel(x,rate,lo+q,at-window*.5,window)>binLevel(x,rate,hi-q,at-window*.5,window))hi-=q;
        else lo+=q;
    }
    double measured=(lo+hi)*.5;
    check(binLevel(x,rate,measured,at-window*.5,window)>.14,"weak carrier");
    return measured;
}
}
int main(){
    constexpr int rate=48000;
    auto input=tone(rate,206.,1.4);
    for(int mode=0;mode<3;mode++){
        Engine e;check(e.prepare(rate),"prepare");
        e.setParameters({0,0,1,mode==2?200.f:0.f,mode==1?300.f:0.f,false});
        e.noteOn(1,57);
        int delay=int(e.latencyFrames());
        auto x=input;
        e.process(x.data(),x.data(),rate/2);
        e.noteOn(2,69);
        e.process(x.data()+rate,x.data()+rate,uint32_t(x.size()/2-rate/2));
        double maxStep=0;
        for(int i=int(rate*.45);i<int(rate*.91);i++)
            maxStep=std::max(maxStep,std::abs(double(x[2*i])-x[2*i-2]));
        double start=.5+double(delay)/rate;
        double before=measure(x,rate,220.,start-.12,.09);
        double after=measure(x,rate,440.,start+.66,.1);
        double expected=mode==0?440.:mode==1?220.*std::sqrt(2.):220.*std::exp2(1.-std::pow(.05,.75));
        double mid=measure(x,rate,expected,start+.15,.036);
        std::printf("Mode %d: %.3f -> %.3f -> %.3f Hz; expected middle %.3f, peak step %.6f\n",mode,before,mid,after,expected,maxStep);
        check(std::abs(before-220)<.45&&std::abs(after-440)<.12&&std::abs(mid-expected)<1.4,"incorrect glide");
        check(maxStep<.026,"phase discontinuity");
    }
}
