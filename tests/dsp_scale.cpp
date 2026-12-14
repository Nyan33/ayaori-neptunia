// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
#include <limits>
using namespace demo;
namespace {
double hz(double midi){return 440.*std::exp2((midi-69.)/12.);}
void config(){
    Engine e;check(e.prepare(48000),"prepare");
    for(int s=0;s<4;++s)for(int t=0;t<12;++t){
        e.setParameters({0,0,1,0,0,true,t,s});e.reset();
        auto p=e.parameters();check(p.chromatic&&p.tonic==t&&p.scale==s,"stored auto settings");
    }
    e.setParameters({0,0,1,0,0,true,std::numeric_limits<int>::max(),std::numeric_limits<int>::min()});
    check(e.parameters().tonic==11&&e.parameters().scale==0,"high tonic and low scale");
    e.setParameters({0,0,1,0,0,true,-3,99});
    check(e.prepare(192000)&&e.parameters().tonic==0&&e.parameters().scale==3,"prepare retained settings");
    std::printf("All 48 auto combinations survive reset; extreme IDs bounded\n");
}
void smoke(){
    Engine e;check(e.prepare(48000),"prepare");
    const auto x=tone(48000,hz(69.23));
    constexpr int expected[]{69,69,70,68}; // A, A, Bb, Ab
    for(int s=0;s<4;s++){
        e.reset();e.setParameters({0,0,1,0,0,true,0,s});
        auto out=run(e,x);
        auto m=e.telemetry();
        check(m.voiced&&m.chromaticNote==expected[s],"C auto targets");
        check(std::abs(m.targetHz-hz(m.chromaticNote))<.01,"C target frequency");
        std::printf("C mode %d: %.2f Hz -> %.2f Hz (key %d)\n",s,m.inputHz,m.targetHz,m.chromaticNote);
    }
}

// Estimate the settled PCM fundamental from positive zero crossings,
// independently of the detector, target value and synthesis phase.
double pcmHz(const Audio& data,int rate,double from,double until){
    double first=-1,last=-1;int cycles=0;
    for(int i=std::max(1,int(rate*from));i<int(rate*until);++i){
        double a=data[(i-1)*2],b=data[i*2];
        if(a<=0&&b>0){
            last=i-1-a/(b-a);
            if(first<0)first=last;else ++cycles;
        }
    }
    check(cycles>=3,"a pitched output was required");
    return rate*double(cycles)/(last-first);
}
double err(double actual,double expected){return std::abs(1200.*std::log2(actual/expected));}
// Independent reference expressed in successive steps instead of pitch-class masks.
int wanted(int t,int s,double x){
    constexpr int steps[][7]={{2,2,1,2,2,2,1},{2,1,2,2,1,2,2},{2,1,2,2,1,3,1}};
    if(!s)return int(std::round(x));
    double best=1.e6;int result=-1;
    for(int n=t-12,i=0;n<128;n+=steps[s-1][i++%7]){
        if(n>=0&&std::abs(n-x)<=best){best=std::abs(n-x);result=n;}
    }
    return result;
}
void matrix(){
    constexpr int rate=24000;
    int count=0;double worst=0;
    Engine e;check(e.prepare(rate),"prepare");
    for(int note=48;note<60;++note)for(double bias:{-.24,.24}){
        double input=note+bias;
        auto src=tone(rate,hz(input),.125);
        for(int s=0;s<4;++s)for(int t=0;t<12;++t){
            e.reset();e.setParameters({0,0,1,0,0,true,t,s});
            auto out=run(e,src,63);
            auto m=e.telemetry();int key=wanted(t,s,input);
            check(m.voiced&&m.chromaticNote==key,"wrong scale note in matrix");
            const double deviation=err(pcmHz(out,rate,.065,.123),hz(key));
            worst=std::max(worst,deviation);
            check(deviation<2.,"PCM pitch off target in matrix");
            ++count;
        }
    }
    std::printf("%d scale combinations, all tonics and modes; PCM worst %.4f cents\n",count,worst);
}
void extremes(){
    double worst=0,worst8k=0;int cases=0;
    for(int rate:{8000,44100,48000,96000,192000}){
        Engine e;check(e.prepare(rate),"prepare");
        for(double input:{36.23,47.87,59.86,60.18,71.81,82.72}){
            auto x=tone(rate,hz(input),.22);
            for(int t:{0,1,10,11})for(int s=1;s<=3;s++){
                e.reset();e.setParameters({0,0,1,0,0,true,t,s});
                auto y=run(e,x);
                int target=wanted(t,s,input);
                auto m=e.telemetry();
                if(!m.voiced||m.chromaticNote!=target)
                    std::fprintf(stderr,"rate %d input %.2f t%d s%d wanted %d got %d from %.2f\n",
                        rate,input,t,s,target,m.chromaticNote,m.inputHz);
                check(m.voiced&&m.chromaticNote==target,"extreme or octave-wrap target");
                auto& band=rate==8000?worst8k:worst;
                band=std::max(band,err(pcmHz(y,rate,.095,.215),hz(target)));++cases;
                // At the highest F0 on 8 kHz input the detector has just
                // over eight samples per cycle. Verify *exact* parity
                // with guiding that same voice by a known MIDI key.
                if(rate==8000||input>80.){
                    e.reset();e.setParameters({0,0,1,0,0,false});e.noteOn(1,float(target));
                    auto guided=run(e,x,96);
                    check(y==guided,"automatic scale differs from the same MIDI target");
                }
            }
        }
    }
    std::printf("%d detector-edge and octave-crossing checks; worst %.4f cents at 44.1k+, %.4f at 8k\n",
                cases,worst,worst8k);
    check(worst<1.&&worst8k<2.5,"edge-note pitch");
}

// A phase-continuous source: no note retrigger at a boundary.
struct Voice {
    static constexpr int rate=48000;
    Engine e;
    double phase=0;
    Voice(){check(e.prepare(rate),"prepare");}
    Audio step(double midi,int frames){
        Audio x(2*frames);
        double increment=tau*hz(midi)/rate;
        for(int i=0;i<frames;++i){
            phase+=increment;
            x[2*i]=x[2*i+1]=float(.4*std::sin(phase));
        }
        return run(e,x,61);
    }
    void autoNote(int key)const{
        auto m=e.telemetry();
        if(!(m.voiced&&!m.noteActive&&m.midiNote==-1&&m.chromaticNote==key))
            std::fprintf(stderr,"wanted %d got %d from %.4f Hz\n",key,m.chromaticNote,m.inputHz);
        check(m.voiced&&!m.noteActive&&m.midiNote==-1&&m.chromaticNote==key,"auto selection");
    }
};
void boundaries(){
    for(int width:{1,2,3}){
        int lo=width==1?59:width==2?60:68;
        int hi=lo+width;
        double midpoint=(lo+hi)*.5;
        Voice v;
        v.e.setParameters({0,0,1,0,0,true,0,width==3?3:1});
        int key=lo;
        for(int cents:{-18,2,-2,3,9,-2,3,-3,-9}){
            const auto y=v.step(midpoint+cents*.01,5200);
            if(cents==9)key=hi;
            if(cents==-9)key=lo;
            v.autoNote(key);
            check(err(pcmHz(y,v.rate,.059,.105),hz(key))<.5,"actual boundary output");
        }
    }
    std::printf("1/2/3-semitone gaps: no flutter within three cents, switches both ways at nine cents\n");
    Voice v;
    Parameters p{0,0,1,0,0,true,0,1};
    v.e.setParameters(p);
    v.step(60.8,5200);v.autoNote(60);
    v.step(61.02,5200);v.autoNote(60);
    const int d=int(v.e.latencyFrames());
    p.tonic=7;v.e.setParameters(p); // same local C-D pair, but acquire a fresh target
    v.step(61.02,d);v.autoNote(60);
    v.step(61.02,1);v.autoNote(62);
    p.tonic=2;v.e.setParameters(p); // now C# is legal
    v.step(61.02,d);v.autoNote(62);
    v.step(61.02,1);v.autoNote(61);
    p.scale=2;v.e.setParameters(p); // D natural minor has C-D
    v.step(61.02,d);v.autoNote(61);
    v.step(61.02,1);v.autoNote(62);
    p.scale=0;v.e.setParameters(p);v.step(61.02,d+1);v.autoNote(61);
    std::printf("Tonic/scale changes and fresh acquisition align precisely after %d frames\n",d);
}
void dormantTonic(){
    Voice a,b;
    Parameters p{0,0,1,0,0,true};
    a.e.setParameters(p);b.e.setParameters(p);
    int index=0;
    for(double key:{60.36,60.52,60.52,60.56,60.48,60.48,60.42}){
        p.tonic=++index;b.e.setParameters(p);
        check(a.step(key,5000)==b.step(key,5000),"inactive tonic disturbed Chromatic");
        a.autoNote(index<=3||index==7?60:61);b.autoNote(a.e.telemetry().chromaticNote);
    }
    std::printf("Chromatic ignores stored tonic, including during boundary holds\n");
}

void priority(){
    Voice v;
    Parameters p{0,0,1,0,0,true,0,1};
    v.e.setParameters(p);
    auto expect=[&](int key,bool held){
        auto y=v.step(69.23,6600);
        auto m=v.e.telemetry();
        if(held)check(m.noteActive&&m.midiNote==key&&m.chromaticNote==-1,"held MIDI priority");
        else v.autoNote(key);
        check(err(pcmHz(y,v.rate,.065,.132),hz(key))<.5,"MIDI/auto pitch takeover");
    };
    expect(69,false);
    v.e.noteOn(1,70);expect(70,true); // Bb is outside C major
    p.scale=3;v.e.setParameters(p);
    expect(70,true); // and C harmonic minor
    v.e.noteOn(2,66,3);expect(66,true);
    v.e.noteOff(2,3);expect(70,true);
    v.e.noteOff(1);expect(68,false);
    v.e.noteOn(5,70);v.e.panic();expect(68,false);
    std::printf("PCM: scale -> excluded MIDI -> new scale -> second excluded MIDI -> held -> auto\n");

    v.e.noteOn(10,66);p.chromatic=false;v.e.setParameters(p);expect(66,true);
    v.e.noteOff(10);auto y=v.step(69.23,6400);
    auto m=v.e.telemetry();
    check(!m.noteActive&&m.chromaticNote==-1&&m.appliedSemitones==0,"auto-off release");
    check(err(pcmHz(y,v.rate,.065,.129),hz(69.23))<.1,"auto-off pitch");
    // All four stored modes must be dormant when the Auto switch is off.
    const auto x=vowel(v.rate,3,242.68,.37,40,90);
    for(int s=0;s<4;++s){
        v.e.reset();p.scale=s;p.tonic=7;v.e.setParameters(p);auto out=run(v.e,x);
        check(std::equal(out.begin()+2*v.e.latencyFrames(),out.end(),x.begin()),"scale leaked into dry");
    }
    std::printf("Auto off: natural after release, dry vowels identical in all four modes\n");
}
void partitions(){
    for(int rate:{8000,44100,48000,96000,192000}){
        auto x=vowel(rate,2,223.99,.53,26.,210.);
        x.resize(x.size()+2*Engine::latencyFor(rate));
        const int n=int(x.size()/2);
        auto render=[&](int block){
            Engine e;check(e.prepare(rate),"prepare");
            const int d=int((rate*24u+999u)/1000u);
            check(int(e.latencyFrames())==d,"changed latency");
            Audio out(x.size());
            for(int i=0,idx=0;i<n;++idx){
                int end=std::min(n,i+int(rate*.023)+idx%13);
                e.setParameters({0,0,1,7,18,true,idx%12,idx%4});
                if(idx==3)e.noteOn(12,65);
                if(idx==7)e.noteOff(12);
                while(i<end){
                    int len=std::min(block,end-i);
                    e.process(x.data()+2*i,out.data()+2*i,len);
                    i+=len;
                }
            }
            return out;
        };
        auto ref=render(256);
        check(ref==render(1)&&ref==render(53),"key automation depends on host block");
    }
    std::printf("Five rates, tonic/scale moves and held MIDI: 1/53/256-frame renders identical\n");
}
}
int main(){
    config();
    smoke();
    boundaries();
    dormantTonic();
    priority();
    partitions();
    matrix();
    extremes();
}
