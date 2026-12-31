// SPDX-License-Identifier: GPL-3.0-or-later
#include "modem/JS8.hpp"
#include <sndfile.h>
#include <filesystem>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <array>
#include <algorithm>
void require(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
std::vector<std::int16_t> load(const std::filesystem::path& path){SF_INFO info{};auto* file=sf_open(path.c_str(),SFM_READ,&info);require(file&&info.samplerate==12000&&info.channels==1,"Invalid sequence WAV");std::vector<std::int16_t> data(info.frames);const auto count=sf_readf_short(file,data.data(),info.frames);sf_close(file);require(count==info.frames,"Short sequence WAV");return data;}
int main(int argc,char** argv){try{require(argc==2,"Missing sequence corpus");const std::filesystem::path directory(argv[1]);JS8::Decoder decoder;int windows=0;
    for(int mode:{0,1,2,4}){
        const auto prefix=std::to_string(mode);const auto positive=load(directory/(prefix+(mode==0||mode==1?"-overlap-close-3.wav":mode==4?"-awgn--22-1.wav":"-awgn-10-1.wav")));
        const auto check=[&](const std::vector<std::int16_t>& samples,bool enhanced,bool sync,int minimum,int maximum,int expected){JS8::DecodeRequest request{samples,mode,windows*30,1500,minimum,maximum,sync,enhanced};std::vector<JS8::Event::Decoded> frames;int started=0,finished=0;std::size_t count=0;decoder.decode(request,[&](const auto& event){if(const auto* frame=std::get_if<JS8::Event::Decoded>(&event))frames.push_back(*frame);if(std::holds_alternative<JS8::Event::DecodeStarted>(event))++started;if(const auto* done=std::get_if<JS8::Event::DecodeFinished>(&event)){++finished;count=done->decoded;}});require(started==1&&finished==1&&count==frames.size(),"Fusion decoder lifecycle/count duplicated");require(int(frames.size())==expected,"Streaming profile/sync/filter decode count changed");++windows;};
        check(positive,true,true,0,5000,mode==0||mode==1?2:1);
        check(load(directory/(prefix+"-noise-negative-8.wav")),true,false,0,5000,0);
        check(load(directory/(prefix+"-silence-negative-10.wav")),true,true,0,5000,0);
        check(positive,true,false,0,500,0);
        const auto clean=load(directory/(prefix+"-awgn-10-1.wav"));check(clean,false,false,0,5000,1);check(clean,true,false,0,5000,1);
    }
    bool invalid=false;try{JS8::DecodeRequest request{{},3};request.enhanced=true;decoder.decode(request,[](const auto&){});}catch(const std::invalid_argument&){invalid=true;}require(invalid,"Enhanced search accepted an unsupported speed");
    std::cout<<windows<<" reused-decoder windows: sync display, filter, profile toggle, no stale noise frames and one lifecycle: PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
