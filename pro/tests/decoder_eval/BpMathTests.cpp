// SPDX-License-Identifier: GPL-3.0-or-later
#include "modem/improved/bp_math.h"
#include <cstdlib>
#include <iostream>
#include <array>
void require(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){
    const float infinity=std::numeric_limits<float>::infinity(),nan=std::numeric_limits<float>::quiet_NaN();
    require(!std::isfinite(2.0f*std::atanh(-1.0f)),"Legacy saturation fixture did not reproduce infinity");
    for(float value:std::array{-infinity,-100000.f,-8.f,-.01f,0.f,.01f,8.f,100000.f,infinity,nan}){const auto channel=js8::bp::channelLlr(value);require(std::isfinite(channel)&&std::abs(channel)<=8,"Non-finite or unbounded channel evidence");if(std::isfinite(value)&&std::abs(value)<=8)require(channel==value,"Ordinary channel evidence changed");}
    require(js8::bp::channelLlr(nan)==0,"Missing NaN evidence was given confidence");
    for(float product:std::array{-infinity,-1.01f,-1.f,-.99999999f,-.99f,-.5f,0.f,.5f,.99f,.99999999f,1.f,1.01f,infinity}){const float message=js8::bp::checkMessage(product);require(std::isfinite(message),"Saturated check message remains infinite");require(message==-js8::bp::checkMessage(-product),"Check-node symmetry changed");if(std::abs(product)<=.99f)require(message==2.f*std::atanh(-product),"Ordinary check message changed");}
    std::cout<<"Radio LDPC saturation, finite channel/check messages and ordinary-evidence preservation: PASS\n";
}
