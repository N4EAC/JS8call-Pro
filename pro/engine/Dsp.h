// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/Codec.h"
#include <span>
#include <memory>

namespace js8pro {
void routeMonoOutput(std::span<const float> mono,std::span<float> interleaved,int channels,int selection);
struct SpectrumFrame {
    std::vector<float> db;
    float binHz = 12000.0f / 4096;
    float rmsDbfs = -120;
    bool clipped = false;
    bool transmitted = false;
    float originHz = 0;
    std::int64_t utcMs = 0;
};
class InputDsp {
public:
    InputDsp();
    ~InputDsp();
    std::vector<std::int16_t> downsample(std::span<const float> mono48k,float gainDb=0);
    std::vector<std::int16_t> convert12k(std::span<const float> mono12k,float gainDb=0);
    SpectrumFrame spectrum(std::span<const std::int16_t> mono12k);
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
std::vector<float> modulate(const WireFrame&, Speed, int offsetHz, double attenuationDb = -12);
int symbolSamples(Speed);
int startDelayMs(Speed);
int framesNeeded(Speed);
}
