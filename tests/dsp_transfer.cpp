// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_support.hpp"
#include <complex>
using namespace demo;
static double frequency(const Audio& data,double target,int rate,double start=.16,double end=.42){
    const int first=int(rate*start),last=int(rate*end);
    auto match=[&](double hz){
        std::complex<double> sum{};
        for(int i=first;i<last;i++)
            sum+=double(data[2*i])*(.5-.5*std::cos(tau*(i-first)/(last-first)))*std::polar(1.,-tau*hz*i/rate);
        return std::abs(sum)*4/(last-first);
    };
    double left=target-2,right=target+2;
    for(int n=0;n<16;n++){
        const double a=(2*left+right)/3.,b=(left+2*right)/3.;
        if(match(a)>match(b))right=b;else left=a;
    }
    double actual=(left+right)*.5;
    check(match(actual)>.34,"low target amplitude");
    return actual;
}
int main(){
    double worst=0;
    for(int rate:{8000,44100,48000,96000,192000}){
        Engine engine;check(engine.prepare(rate),"prepare");
        for(float midi:{45.f,57.f,61.f,69.f,77.f}){
            engine.reset();engine.setParameters({0,0,1,0,0,false});
            engine.noteOn(1,midi);auto y=run(engine,tone(rate,211.,.45));
            double target=440*std::exp2((midi-69)/12.);
            double measured=frequency(y,target,rate);
            double cents=1200*std::abs(std::log2(measured/target));
            worst=std::max(worst,cents);
            check(cents<1.,"target pitch");
        }
        engine.reset();engine.setParameters({12,0,0,0,0,false});
        auto up=run(engine,tone(rate,196.,.46),64);
        check(std::abs(frequency(up,392,rate)-392)<.09,"transpose");
        engine.reset();engine.setParameters({0,8,1,0,0,false});
        auto formants=run(engine,tone(rate,220.,.46),64);
        check(std::abs(frequency(formants,220,rate)-220)<.09,"formant changes fundamental");
    }
    std::printf("25 MIDI transfers, 5 octave transpositions, 5 formant-only checks. Worst error %.4f cents\n",worst);
}
