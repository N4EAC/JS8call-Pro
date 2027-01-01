// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <span>
namespace js8pro {
inline int effectiveOutputDb(int base,int trim){return std::clamp(base+std::clamp(trim,-24,24),-60,0);}
// Waveforms retain their queued base level. Apply the live level difference
// immediately before the output transport; a 5ms ramp avoids knob-step clicks.
class OutputGain {
    float current_=1,target_=1;
    unsigned remaining_=0;
public:
    void targetDb(int difference){
        const float next=std::pow(10.,std::clamp(difference,-60,60)/20.);
        if(next!=target_){target_=next;remaining_=240;}
    }
    void apply(std::span<const float> input,std::span<float> output){
        for(std::size_t i=0;i<input.size();++i){
            if(remaining_){current_+=(target_-current_)/remaining_;--remaining_;}
            else current_=target_;
            output[i]=std::clamp(input[i]*current_,-1.f,1.f);
        }
    }
};
}
