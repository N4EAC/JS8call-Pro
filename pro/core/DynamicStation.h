// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
namespace js8pro {
// Runtime API values never replace the configured profile. Callers trim API
// strings and validate the effective settings before committing an update.
struct DynamicStation {
    std::string grid,info,status;
    StationSettings effective(StationSettings configured,bool enabled) const {
        if(enabled){
            if(grid.size()>=4)configured.grid=grid;
            if(!info.empty())configured.info=info;
            if(!status.empty())configured.status=status;
        }
        return configured;
    }
    void enabling(bool wasEnabled,bool enabled){if(enabled&&!wasEnabled)grid.clear();}
};
}
