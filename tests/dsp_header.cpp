// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp/neptunia.hpp"
#include <type_traits>
using namespace neptunia;
static_assert(Engine::latencyFor(8000)==192 && Engine::latencyFor(44100)==1059);
static_assert(Engine::latencyFor(48000)==1152 && Engine::latencyFor(192000)==4608);
static_assert(Engine::analysisHopFor(44100)==176 && Engine::analysisHopFor(48000)==192);
static_assert(std::is_nothrow_move_constructible_v<Engine>);
static_assert(std::is_nothrow_swappable_v<Engine>);
static_assert(parameterSpecs[5].id==8206 && !Parameters{}.chromatic);
static_assert(parameterSpecs.size()==8 && parameterSpecs[6].id==8207 && parameterSpecs[7].id==8208);
static_assert(parameterSpecs[6].high==11 && parameterSpecs[7].high==3);
constexpr Parameters oldPreset{0,0,1,35,25,true};
static_assert(oldPreset.chromatic && oldPreset.tonic==0 && oldPreset.scale==0);
int main(){return 0;}
