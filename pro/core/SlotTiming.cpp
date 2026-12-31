// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/SlotTiming.h"
namespace js8pro {
SlotTiming slotTiming(std::int64_t utcMs,int driftMs,Speed speed,bool monitoring,bool transmitting){
    const int period=mode(speed).periodSeconds*1000;const bool active=monitoring||transmitting;
    const auto phase=((utcMs%period)+(driftMs%period)+2LL*period)%period;
    return {active?static_cast<int>(phase):0,period,active};
}
}
