// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
#include <algorithm>
#include <vector>
namespace js8pro {
// Upstream CPlotter::wheelEvent uses direction, not wheel magnitude. Ordinary
// steps snap down to the 10-Hz grid before stepping; Ctrl/Cmd uses 1 Hz.
inline int waterfallWheelOffset(int current,int rotation,bool fine){
    current=std::clamp(current,0,5000);
    const int direction=(rotation>0)-(rotation<0);
    if(!direction)return current;
    return std::clamp(fine?current+direction:current/10*10+direction*10,0,5000);
}
inline std::vector<int> filterWidthPresets(Speed speed){
    std::vector<int> result;for(const int width:{25,50,75,100,250,500,750,1000,1500,2000})if(width>=minimumFilterWidth(speed))result.push_back(width);return result;
}
}
