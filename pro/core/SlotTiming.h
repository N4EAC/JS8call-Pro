// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
namespace js8pro {
struct SlotTiming {
    int elapsedMs=0,periodMs=15000;
    bool active=false;
    bool operator==(const SlotTiming&) const=default;
};
// Upstream guiUpdate: fmod(DriftingDateTime UTC, m_TRperiod), zero when RX/TX stop.
// Milliseconds allow smooth painting; displayed seconds remain the upstream floor.
SlotTiming slotTiming(std::int64_t utcMs,int driftMs,Speed speed,bool monitoring,bool transmitting);
}
