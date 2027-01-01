// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
namespace js8pro {
struct AspectFit {double x=0,y=0,width=0,height=0,scale=0;};
// Fit and center an instrument without changing its geometry or stretching text.
inline AspectFit fitAspect(double width,double height,double referenceWidth,double referenceHeight) {
    if(!std::isfinite(width)||!std::isfinite(height)||!std::isfinite(referenceWidth)||!std::isfinite(referenceHeight)||width<=0||height<=0||referenceWidth<=0||referenceHeight<=0)return {};
    const double scale=std::min(width/referenceWidth,height/referenceHeight);
    const double w=referenceWidth*scale,h=referenceHeight*scale;
    return {(width-w)/2,(height-h)/2,w,h,scale};
}
// Clamp a divider while reserving usable content on both sides. Values are in caller units.
inline int fitSash(int extent,int desired,int before,int after,int sash) {
    const int usable=std::max(0,extent-std::max(0,sash));
    before=std::max(0,before);after=std::max(0,after);
    if(usable<before+after)return before+after?int(static_cast<long long>(usable)*before/(before+after)):usable/2;
    return std::clamp(desired,before,usable-after);
}
}
