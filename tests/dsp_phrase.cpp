// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_phrase_fixture.hpp"
#include <cstdio>
#include <filesystem>
using namespace phrase;
namespace {
void write(const char* path,const Audio& audio){
    namespace fs=std::filesystem;
    std::error_code ec;
    check(fs::symlink_status(path,ec).type()==fs::file_type::not_found,"choose a new output file");
    std::FILE* out=nullptr;
#if defined(_MSC_VER)
    if(fopen_s(&out,path,"wbx")!=0)out=nullptr;
#else
    out=std::fopen(path,"wbx");
#endif
    check(out!=nullptr,"cannot create listening file");
    auto put=[&](uint32_t x,int n=4){for(int i=0;i<n;++i){std::fputc(int(x&255),out);x>>=8;}};
    auto text=[&](const char* tag,int n){std::fwrite(tag,1,std::size_t(n),out);};
    uint32_t bytes=uint32_t(audio.size()*2);
    text("RIFF",4);put(36+bytes);text("WAVEfmt ",8);put(16);put(1,2);put(2,2);
    put(rate);put(rate*4);put(4,2);put(16,2);text("data",4);put(bytes);
    for(auto x:audio)put(uint16_t(std::lround(32767*.86*x)),2);
    bool ok=std::ferror(out)==0;
    check(std::fclose(out)==0&&ok,"listening file");
}
}
int main(int argc,char** argv){
    Take take;auto natural=take.run(0),bright=take.run(5);
    std::printf("Natural formant\n");take.verify(natural);
    std::printf("Raised 5 st\n");take.verify(bright);
    if(argc==2){
        Audio out;
        for(auto* x:{&take.src,&natural,&bright}){
            out.insert(out.end(),x->begin(),x->end());out.resize(out.size()+rate/2);
        }
        write(argv[1],out);
    }
}
