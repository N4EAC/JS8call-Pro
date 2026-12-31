// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

// Independent test model, NOT AetherSDR or a radio implementation. Header and
// channel interpretation model the saved public 26.12.4 TciIoWorker source.
// The continuous FIR is an approximation, not Aether's r8brain resampler.
namespace aether_test {
inline std::uint32_t word(std::span<const std::uint8_t> bytes,std::size_t i) {
    if(bytes.size()<(i+1)*4)throw std::runtime_error("short emulator header");
    const auto p=bytes.data()+i*4;
    return p[0]+(std::uint32_t(p[1])<<8)+(std::uint32_t(p[2])<<16)+(std::uint32_t(p[3])<<24);
}
inline void word(std::vector<std::uint8_t>& bytes,std::size_t i,std::uint32_t value) {
    for(unsigned j=0;j<4;++j)bytes.at(i*4+j)=static_cast<std::uint8_t>(value>>(8*j));
}
struct Datagram { unsigned sequence; std::vector<std::int16_t> samples; };
class Playback {
    std::array<double,96> taps_{},history_{};
    std::size_t cursor_=0,phase_=0;
    std::vector<std::int16_t> tail_;
    void native(double value) {
        value*=gain;
        if(std::abs(value)>1)++clips;
        value=std::clamp(value,-1.0,1.0);
        auto sample=static_cast<std::int16_t>(std::lrint(value*32767));
        samples.push_back(sample);tail_.push_back(sample);
        if(tail_.size()==128){datagrams.push_back({unsigned(datagrams.size()&15),tail_});tail_.clear();}
    }
public:
    double gain=.5;
    std::uint64_t scalarSamples=0,sourceFrames=0,clips=0,pairedBuffers=0,ignoredBytes=0;
    std::vector<std::int16_t> samples;
    std::vector<float> inputMono;
    std::vector<Datagram> datagrams;
    Playback() {
        constexpr double pi=3.14159265358979323846,cutoff=.225;
        double sum=0;
        for(std::size_t i=0;i<taps_.size();++i){
            const double x=double(i)-(taps_.size()-1)/2.;
            taps_[i]=std::sin(2*pi*cutoff*x)/(pi*x)*(.54-.46*std::cos(2*pi*i/(taps_.size()-1)));
            sum+=taps_[i];
        }
        for(auto& t:taps_)t/=sum;
    }
    void accept(std::span<const std::uint8_t> bytes) {
        if(bytes.size()<64||word(bytes,6)!=2||word(bytes,3)!=0)throw std::runtime_error("invalid emulator TX frame");
        const auto format=word(bytes,2),rate=word(bytes,1),declared=word(bytes,5);
        if((format!=0&&format!=3)||(rate!=48000&&rate!=24000))throw std::runtime_error("unsupported emulator TX format/rate");
        const auto width=format==3?4U:2U;
        const auto count=std::min<std::size_t>(declared,(bytes.size()-64)/width);
        if(!count)throw std::runtime_error("empty emulator TX payload");
        ignoredBytes+=bytes.size()-64-count*width;
        std::vector<double> pcm;pcm.reserve(count);
        for(std::size_t i=0;i<count;++i){
            double value;
            if(format==3)value=std::bit_cast<float>(word(bytes,16+i));
            else {const auto p=bytes.data()+64+i*2;value=static_cast<std::int16_t>(p[0]+(std::uint16_t(p[1])<<8))/32768.;}
            if(!std::isfinite(value))throw std::runtime_error("non-finite emulator TX sample");
            pcm.push_back(value);
        }
        bool paired=false;
        if(format==3&&count>=2&&count%2==0){
            const auto pairs=std::min<std::size_t>(count/2,128);
            std::size_t equal=0;
            for(std::size_t i=0;i<pairs;++i)if(std::abs(pcm[2*i]-pcm[2*i+1])<1e-6)++equal;
            paired=equal>=pairs*9/10;
        }
        scalarSamples+=count;if(paired)++pairedBuffers;
        const auto frames=paired?count/2:count;
        sourceFrames+=frames;
        for(std::size_t i=0;i<frames;++i){
            const double value=pcm[i*(paired?2:1)];
            inputMono.push_back(static_cast<float>(value));
            if(rate==24000){native(value);continue;}
            history_[cursor_]=value;cursor_=(cursor_+1)%history_.size();
            if(++phase_%2==0){
                double out=0;
                for(std::size_t t=0;t<taps_.size();++t)out+=taps_[t]*history_[(cursor_+history_.size()-1-t)%history_.size()];
                native(out);
            }
        }
    }
};

// Independent WSJT-X wire-layout adapter. This does not run WSJT-X itself.
// onBinaryReceived allocates 2*length floats, readAudioData/load initializes
// length floats as duplicated L/R. Zero-fill the unused part deterministically.
inline std::vector<std::uint8_t> wsjtReply(std::span<const float> source) {
    std::vector<std::uint8_t> result(64+source.size()*16,0);
    word(result,1,48000);word(result,2,3);word(result,5,source.size()*2);word(result,6,2);
    // channels is deliberately 0: this reference layout does not initialize it.
    for(std::size_t i=0;i<source.size();++i){
        const auto integer=static_cast<std::int16_t>(std::lrint(std::clamp(source[i],-1.f,1.f)*32767));
        const float value=.999f/32767.f*integer;
        word(result,16+2*i,std::bit_cast<std::uint32_t>(value));word(result,17+2*i,std::bit_cast<std::uint32_t>(value));
    }
    return result;
}
inline double toneSnr(std::span<const std::int16_t> samples,double hz=1500) {
    if(samples.size()<4096)throw std::runtime_error("tone measurement too short");
    samples=samples.subspan(1024,samples.size()-2048);
    constexpr double pi=3.14159265358979323846;
    std::array<std::array<double,4>,3> fit{};
    for(std::size_t i=0;i<samples.size();++i){
        const double basis[]={std::sin(2*pi*hz*i/24000),std::cos(2*pi*hz*i/24000),1};
        for(unsigned row=0;row<3;++row){for(unsigned col=0;col<3;++col)fit[row][col]+=basis[row]*basis[col];fit[row][3]+=basis[row]*samples[i];}
    }
    for(unsigned i=0;i<3;++i){
        const auto scale=fit[i][i];for(unsigned col=i;col<4;++col)fit[i][col]/=scale;
        for(unsigned row=0;row<3;++row)if(row!=i){const auto factor=fit[row][i];for(unsigned col=i;col<4;++col)fit[row][col]-=factor*fit[i][col];}
    }
    const double a=fit[0][3],b=fit[1][3],dc=fit[2][3];double noise=0;
    for(std::size_t i=0;i<samples.size();++i){const double error=samples[i]-dc-a*std::sin(2*pi*hz*i/24000)-b*std::cos(2*pi*hz*i/24000);noise+=error*error;}
    return 10*std::log10((a*a+b*b)*samples.size()/2/std::max(noise,1e-20));
}
}
