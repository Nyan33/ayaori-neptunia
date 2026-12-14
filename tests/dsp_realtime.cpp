// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_voice.hpp"
#include <new>
#include <chrono>
#include <limits>
#include <cstdlib>
#include <cstddef>
#if defined(_WIN32)
#include <malloc.h>
#endif

namespace {
thread_local bool recording=false;
thread_local unsigned calls=0;
}
#if !defined(NEPTUNIA_SANITIZER) && !defined(__SANITIZE_ADDRESS__)
namespace {
void* reserve(std::size_t n,std::size_t align=0) {
    if(recording)++calls;
    if(n==0)n=1;
    void* p=nullptr;
    if(align==0)p=std::malloc(n);
#if defined(_WIN32)
    else p=_aligned_malloc(n,align);
#else
    else if(posix_memalign(&p,align,n)!=0)p=nullptr;
#endif
    if(!p)throw std::bad_alloc();
    return p;
}
void release(void* p,bool aligned=false) noexcept {
    if(recording&&p)++calls;
#if defined(_WIN32)
    if(aligned){_aligned_free(p);return;}
#else
    (void)aligned;
#endif
    std::free(p);
}
}
void* operator new(std::size_t n){return reserve(n);}
void* operator new[](std::size_t n){return reserve(n);}
void* operator new(std::size_t n,std::align_val_t a){return reserve(n,std::size_t(a));}
void* operator new[](std::size_t n,std::align_val_t a){return reserve(n,std::size_t(a));}
void operator delete(void* p) noexcept {release(p);}
void operator delete[](void* p) noexcept {release(p);}
void operator delete(void* p,std::size_t) noexcept {release(p);}
void operator delete[](void* p,std::size_t) noexcept {release(p);}
void operator delete(void* p,std::align_val_t) noexcept {release(p,true);}
void operator delete[](void* p,std::align_val_t) noexcept {release(p,true);}
void operator delete(void* p,std::size_t,std::align_val_t) noexcept {release(p,true);}
void operator delete[](void* p,std::size_t,std::align_val_t) noexcept {release(p,true);}
#endif
using namespace demo;
int main(){
    using Clock=std::chrono::steady_clock;
    for(int rate:{8000,44100,48000,96000,192000}){
        auto x=vowel(rate,0,180,1.56,13.);
        Engine e,handoff;check(e.prepare(rate),"prepare");
        Audio out(x.size());
        const auto start=Clock::now();
        recording=true;
        e.reset();
        for(int i=0;i<int(x.size()/2);i+=97){
            const auto idx=uint32_t(i/97);
            if(idx%101==0)e.noteOn(idx+1,float(54+idx%17));
            if(idx%109==0)e.noteOff(idx+1);
            if(idx%501==0)e.panic();
            if(idx%71==0)e.setParameters({float(int(idx%12)-6),4,.87f,49,82,true,int(idx%12),int(idx%4)});
            if(idx%41==0){handoff.swap(e);e.swap(handoff);}
            e.process(x.data()+2*i,out.data()+2*i,std::min(97,int(x.size()/2)-i));
            check(std::isfinite(e.telemetry().targetHz),"invalid target");
        }
        recording=false;
        double seconds=std::chrono::duration<double>(Clock::now()-start).count();
        check(!calls,"heap traffic during operation");
        check(std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v);}),"non-finite output");
        std::printf("rate=%6d state=%zu B offline CPU wall / audio %.4f, peak %.4f\n",rate,e.storageBytes(),
            seconds/1.56,*std::max_element(out.begin(),out.end()));
    }
    Engine e;check(e.prepare(48000),"prepare");
    float inf=std::numeric_limits<float>::infinity(),nan=std::numeric_limits<float>::quiet_NaN();
    e.setParameters({nan,inf,2,-1,1.e30f,false});e.noteOn(0,200);e.noteOn(1,nan);
    auto p=e.parameters();
    check(p.transposeSemitones==0&&p.formantSemitones==0&&p.correction==1&&p.speedMs==0&&p.glideMs==500,"parameter validation");
    Audio invalid(4400,nan);invalid[9]=inf;
    auto y=run(e,invalid);
    check(std::all_of(y.begin(),y.end(),[](float v){return v==0;}),"non-finite input");
#if !defined(NEPTUNIA_SANITIZER) && !defined(__SANITIZE_ADDRESS__)
    std::printf("C++ allocation/deallocation counter: %u; malformed input sanitized\n",calls);
#else
    std::printf("Allocation interposition disabled under sanitizer; malformed input sanitized\n");
#endif
}
