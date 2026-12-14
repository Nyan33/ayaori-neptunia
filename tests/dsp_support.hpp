// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp/neptunia.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <vector>
namespace demo {
using namespace neptunia;
inline constexpr double tau=2*std::numbers::pi_v<double>;
inline void check(bool result,const char* why){
    if(!result){std::fprintf(stderr,"FAILED: %s\n",why);std::exit(1);}
}
using Audio=std::vector<float>;
inline Audio tone(int rate,double hz,double seconds=.32,bool weak=false){
    Audio data(std::size_t(std::round(rate*seconds))*2);
    for(std::size_t i=0;i<data.size()/2;i++){
        double x=tau*hz*double(i)/rate;
        double s=weak?.015*std::sin(x)+.3*std::sin(2*x)+.13*std::sin(3*x+.43):.4*std::sin(x);
        data[2*i]=float(s);data[2*i+1]=float(-s*.5);
    }
    return data;
}
inline Audio run(Engine& engine,const Audio& in,int block=127){
    Audio out(in.size());int size=int(in.size()/2);
    for(int i=0;i<size;i+=block)engine.process(in.data()+2*i,out.data()+2*i,std::min(block,size-i));
    return out;
}
} // namespace demo
