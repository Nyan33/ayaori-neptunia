// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_support.hpp"
using namespace demo;
int main(){
    constexpr int rate=48000;
    auto input=tone(rate,220.,3.);
    Engine e;check(e.prepare(rate),"prepare");
    int at=0;
    auto step=[&](int n){
        Audio out(2*n);
        check((at+n)*2<=int(input.size()),"test buffer");
        e.process(input.data()+at*2,out.data(),n);
        at+=n;return e.telemetry();
    };
    auto note=[&](int n,float hz){
        auto t=e.telemetry();check(t.midiNote==n&&std::abs(t.targetHz-hz)<.12,"target");
    };
    Parameters p{};p.glideMs=0;p.speedMs=0;
    e.setParameters(p);step(7200);note(-1,220);
    int d=int(e.latencyFrames());
    e.noteOn(7,64,5);step(d);note(-1,220);step(1);note(64,329.628f);
    e.noteOn(7,69,4);step(d+1);note(69,440);
    e.noteOff(7,1);step(d+1);note(69,440);
    e.noteOff(7,4);step(d+1);note(64,329.628f);
    e.noteOn(7,67,5);step(d+1);note(67,391.995f);
    e.panic();step(d+1);note(-1,220);
    p.transposeSemitones=3;e.setParameters(p);e.noteOn(1,69);
    step(d+1);note(69,523.251f);
    p.correction=.5f;p.transposeSemitones=0;e.setParameters(p);
    step(d+1);note(69,311.127f);
    std::printf("MIDI: exact delayed edge, lane/id, last held, retrigger, panic, correction depth and transpose\n");
    e.panic();p.speedMs=100;p.correction=1;e.setParameters(p);step(d+140);
    e.noteOn(1,69);
    step(d);check(std::abs(e.telemetry().appliedSemitones)<.01,"improper anticipation");
    step(2400);float halfway=e.telemetry().appliedSemitones;
    step(2400);float full=e.telemetry().appliedSemitones;
    check(std::abs(halfway-12*(1-std::sqrt(.05)))<.02&&std::abs(full-11.4)<.02,"retune time");
    std::printf("Speed 100 ms: %.3f st at 50 ms, %.3f st at 100 ms\n",halfway,full);
    p.speedMs=0;p.glideMs=100;e.setParameters(p);step(d+1);
    e.noteOn(2,57);step(d+2400);note(57,311.127f); // display shows held MIDI, not the in-between pitch
    step(2400);note(57,220);
    e.noteOff(2);step(d+1200);note(69,261.626f);step(3600);note(69,440);
    e.panic();e.noteOn(5,57);step(d+1);note(57,220);
    std::printf("Glide: linear semitones, 100 ms legato, return to held, panic starts a new phrase\n");
    e.reset();p.chromatic=true;e.setParameters(p);
    input=tone(rate,225);at=0;
    step(5000);note(-1,220);
    check(e.telemetry().chromaticNote==57,"missing chromatic target");
    e.noteOn(2,60);step(d+10);note(60,261.626f);
    check(e.telemetry().chromaticNote==-1,"held override must hide scale target");
    e.noteOff(2);step(d+10);note(-1,220);
    e.panic();p.chromatic=false;p.glideMs=0;e.setParameters(p);
    for(unsigned i=0;i<192;++i)e.noteOn(i+1,i==0?52.f:float(60+i%12),i/12);
    step(d+1);note(71,493.883f);
    for(int i=191;i>0;i--)e.noteOff(unsigned(i+1),unsigned(i/12));
    step(d+1);note(52,164.814f);
    std::printf("16 lanes x 12 voices recover the first note after 191 releases\n");
    e.reset();p.chromatic=true;e.setParameters(p);
    auto bend=tone(rate,220.,.6);double phase=0;
    for(std::size_t j=0;j<bend.size()/2;j++){
        double cents=j<8000?42:j<16000?52:59;
        phase+=tau*220.*std::exp2(cents/1200.)/rate;
        bend[2*j]=bend[2*j+1]=float(.4*std::sin(phase));
    }
    input=std::move(bend);at=0;
    step(6400);check(e.telemetry().chromaticNote==57,"initial semitone");
    step(8000);check(e.telemetry().chromaticNote==57,"hysteresis at 52 cents");
    step(8000);check(e.telemetry().chromaticNote==58,"switch past 55 cents");
    std::printf("Chromatic: MIDI override, fallback and held 52-cent boundary\n");
}
