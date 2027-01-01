// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/Dsp.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace js8pro {
// History is display data, not modem/audio input. Hundredth-dB storage keeps
// calibration/interpolation within .005 dB while halving retained sample bytes.
struct PackedSpectrum {
    std::vector<std::int16_t> db;
    float originHz=0,binHz=12000.f/4096;
    bool transmitted=false;
    explicit PackedSpectrum(const SpectrumFrame& frame):originHz(frame.originHz),binHz(frame.binHz),transmitted(frame.transmitted){
        db.reserve(frame.db.size());for(float value:frame.db)db.push_back(static_cast<std::int16_t>(std::lround(std::clamp(std::isfinite(value)?value:-180.f,-180.f,120.f)*100)));
    }
    float sample(float hz) const {
        if(binHz<=0)return -120;const float bin=(hz-originHz)/binHz;if(bin<0)return -120;
        const auto lo=std::size_t(bin);if(lo+1>=db.size())return -120;
        return std::lerp(float(db[lo]),float(db[lo+1]),bin-lo)/100.f;
    }
};
}
