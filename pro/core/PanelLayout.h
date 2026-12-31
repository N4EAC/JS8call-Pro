// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
namespace js8pro {
// Clamp a divider while reserving usable content on both sides. Values are in caller units.
inline int fitSash(int extent,int desired,int before,int after,int sash) {
    const int usable=std::max(0,extent-std::max(0,sash));
    before=std::max(0,before);after=std::max(0,after);
    if(usable<before+after)return before+after?int(static_cast<long long>(usable)*before/(before+after)):usable/2;
    return std::clamp(desired,before,usable-after);
}
}
