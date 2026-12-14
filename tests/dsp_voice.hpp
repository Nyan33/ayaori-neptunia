// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp_support.hpp"
#include <complex>
// Original analytical signal fixtures. No field recordings or game audio.
// Resonance centers are test coordinates, not a model of a named singer.
namespace demo {
inline constexpr double shape[5][3]={
    {675,1270,2490},{350,925,2440},{320,2180,3010},{525,970,2580},{465,1840,2600}
};
inline Audio vowel(int rate,int v,double pitch,double seconds=.60,double vibrato=0,double slope=0){
    constexpr int n=2048;
    std::array<double,n> cycle{};
    const int count=std::min(96,int(std::min(10300.,.44*rate)/pitch));
    for(int k=1;k<=count;k++){
        const double f=k*pitch;
        auto peak=[f,v](int i,double width){
            const auto x=(f-shape[v][i])/width;
            return std::exp(-.5*x*x);
        };
        double a=.055/std::sqrt(k)+.9*peak(0,83)+.7*peak(1,112)+.34*peak(2,157);
        if(k==1)a+=.25;
        const double phase=-.49*k-.007*k*k+
            std::atan2(93.,shape[v][0]-f)+std::atan2(120.,shape[v][1]-f)+std::atan2(180.,shape[v][2]-f);
        for(int i=0;i<n;++i)cycle[i]+=a*std::sin(tau*k*i/n+phase);
    }
    double peak=0;for(auto val:cycle)peak=std::max(peak,std::abs(val));
    Audio out(2*std::size_t(std::round(rate*seconds)));
    double phase=0;
    for(std::size_t i=0;i<out.size()/2;++i){
        double t=double(i)/rate;
        double cents=vibrato*std::sin(tau*5.2*t)+slope*(t/seconds-.5);
        phase+=pitch*std::exp2(cents/1200.)*n/rate;
        if(phase>=n)phase-=n;
        const auto j=int(phase);
        auto raw=std::lerp(cycle[j],cycle[(j+1)%n],phase-j);
        auto amp=std::clamp(std::min(t/.025,(seconds-t)/.043),0.,1.);
        const auto signal=float(.58*raw*amp/peak);
        out[i*2]=signal;out[i*2+1]=signal*.78f;
    }
    return out;
}
inline double binLevel(const Audio& x,int rate,double f,double start=.18,double duration=.23){
    int from=int(rate*start),n=int(rate*duration);
    check((n+from)*2<=int(x.size()),"FFT window out of range");
    std::complex<double> sum{};
    const auto step=std::polar(1.,-tau*f/rate);
    std::complex<double> rotation=1.;
    for(int i=0;i<n;i++){
        sum+=rotation*double(x[2*(from+i)])*(.5-.5*std::cos(tau*i/n));
        rotation*=step;
    }
    return std::abs(sum)*4/n;
}
inline double resonance(const Audio& x,int rate,double key,double center,double window){
    double best=0,result=0;
    for(int h=1;h*key<=center+window;h++){
        if(h*key<center-window)continue;
        auto level=binLevel(x,rate,h*key);
        if(level>best){best=level;result=h*key;}
    }
    check(best>.008,"silent resonance");
    return result;
}
} // namespace demo
