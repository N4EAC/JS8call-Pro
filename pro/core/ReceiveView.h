// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "messaging/Store.h"
#include <cstdlib>
namespace js8pro {
inline bool receiveInView(const Activity& a,const StationState& station){
    if(a.transmitted)return true;
    const auto& call=station.settings.callsign;
    if(!call.empty()&&(a.to==call||a.to==baseCall(call)))return true;
    const auto received=(a.dialHz?a.dialHz:station.requestedDialHz)+a.offsetHz;
    const auto selected=station.requestedDialHz+station.offsetHz;
    return std::llabs(received-selected)<=mode(a.speed).receiveThresholdHz;
}
}
