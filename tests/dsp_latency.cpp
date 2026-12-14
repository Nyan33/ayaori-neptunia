// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
#include <random>
using namespace demo;
int main(){
    std::mt19937 rng(44);
    std::size_t sum=0;
    for(int rate:{8000,11025,22050,32000,44100,48000,88200,96000,176400,192000}){
        Engine engine;check(engine.prepare(rate),"prepare");
        int latency=int(engine.latencyFrames()),n=rate/4;
        // A sparse transient remains at its exact frame, independent of
        // parameter changes, input and process block boundaries.
        auto in=Audio(2*(n+latency));
        for(auto index:{0,n/4,3*n/4,n-1})in[2*index]=.45f;
        engine.setParameters({7,-4,1,1,2,true});engine.noteOn(1,63);
        auto impulse=run(engine,in,73);
        for(int i=0;i<n+latency;++i){
            check(impulse[2*i]==(i<latency?0:in[(i-latency)*2])&&impulse[2*i+1]==0,
                  "wet impulse moved");
        }
        auto x=vowel(rate,0,161.,.43);
        x.resize(x.size()+2*latency);
        auto score=[&](int size){
            int pos=0;engine.reset();Audio output(x.size());
            auto render=[&](int end){
                while(pos<end){
                    int length=std::min(size>0?size:int(1+rng()%256),end-pos);
                    engine.process(&x[2*pos],&output[2*pos],length);
                    pos+=length;
                }
            };
            engine.setParameters({});
            render(int(rate*.09)+7);engine.noteOn(7,60);
            render(int(rate*.185)+3);engine.noteOn(3,62.5f);
            render(int(rate*.218)+5);engine.noteOff(3);
            render(int(rate*.273)+3);engine.setParameters({-2,5,.88f,35,100,false});
            render(int(rate*.346)+7);engine.panic();engine.setParameters({});
            render(int(x.size()/2));
            return output;
        };
        auto ref=score(256);
        for(int size:{1,53,0})check(ref==score(size),"callback partition changed output");
        for(int i=0;i<int(rate*.09)+7;++i)check(ref[2*(i+latency)]==x[2*i],"MIDI early");
        for(int i=int(rate*.36);i<n+int(rate*.17);++i)
            check(ref[2*(i+latency)]==x[2*i],"release did not return to dry");
        sum+=ref.size()/2;
    }
    std::printf("10 sample rates; impulses align through wet path; %zu rendered frames x 4 callback partitions matched exactly\n",sum);
}
