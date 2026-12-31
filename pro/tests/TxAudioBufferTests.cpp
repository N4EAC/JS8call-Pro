// SPDX-License-Identifier: GPL-3.0-or-later
#include "tci/TxAudioBuffer.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
using namespace js8pro;
void require(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
    for(const std::size_t quantum:{512,1024,2048,4096}) {
        TxAudioBuffer buffer;
        std::vector<float> input(TxAudioBuffer::capacity);
        for(std::size_t i=0;i<input.size();++i)input[i]=i%32==0?0.0f:.7f*std::cos(i*2*3.141592653589793*1500/48000);
        buffer.append(std::span(input).first(480));
        require(buffer.take(quantum,false).empty()&&buffer.size()==480,"Unprimed TX consumed a partial request");
        buffer.append(std::span(input).subspan(480));
        std::vector<float> output;
        // Up to 341 ms of back-to-back clock requests without producer wakeup.
        for(std::size_t requested=0;requested<16384;requested+=quantum){auto block=buffer.take(quantum,false);output.insert(output.end(),block.begin(),block.end());}
        while(!buffer.empty()){auto block=buffer.take(quantum,true);output.insert(output.end(),block.begin(),block.end());}
        require(input==output,"Burst requests changed/omitted PCM, including real zero crossings");
        require(buffer.take(quantum,true).empty(),"Drained TX replayed old samples");
        buffer.clear();buffer.append(std::span(input).first(37));
        require(buffer.take(quantum,true)==std::vector<float>(input.begin(),input.begin()+37),"Short final TX frame was dropped");
        buffer.clear();buffer.append(std::span(input).first(TxAudioBuffer::prefill));
        for(std::size_t i=0;i<TxAudioBuffer::prefill;i+=quantum)buffer.take(quantum,false);
        bool rejected=false;try{buffer.take(quantum,false);}catch(const std::runtime_error&){rejected=true;}
        require(rejected,"Actual mid-stream starvation inserted silence instead of failing");
        buffer.clear();require(buffer.take(quantum,false).empty(),"Abort did not reset priming state");
        buffer.append(input);rejected=false;try{buffer.append(std::span(input).first(1));}catch(const std::length_error&){rejected=true;}
        require(rejected,"Unbounded TX reserve accepted");
    }
    std::cout<<"TX reserve: exact PCM through burst requests, real zeros, tail, underrun and reset passed\n";
}
