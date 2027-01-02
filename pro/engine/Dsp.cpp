// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/Dsp.h"
#include "commons.h"
#include <fftw3.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace js8pro {
void routeMonoOutput(std::span<const float> mono,std::span<float> output,int channels,int selection){if(channels<1||channels>2||selection<0||selection>2||(selection&&channels<2)||output.size()!=mono.size()*channels)throw std::invalid_argument("Unsupported audio channel routing.");std::fill(output.begin(),output.end(),0);for(std::size_t i=0;i<mono.size();++i){if(selection==2){output[i*channels]=mono[i];output[i*channels+1]=mono[i];}else output[i*channels+selection]=mono[i];}}

namespace {
// Detector.cpp: the existing 49-tap 48 kHz -> 12 kHz anti-alias filter.
constexpr std::array<float,49> lowpass{
     0.000861074040f,  0.010051920210f,  0.010161983649f,  0.011363155076f,
     0.008706594219f,  0.002613872664f, -0.005202883094f, -0.011720748164f,
    -0.013752163325f, -0.009431602741f,  0.000539063909f,  0.012636767098f,
     0.021494659597f,  0.021951235065f,  0.011564169382f, -0.007656470131f,
    -0.028965787341f, -0.042637874109f, -0.039203309748f, -0.013153301537f,
     0.034320769178f,  0.094717832646f,  0.154224604789f,  0.197758325022f,
     0.213715139513f,  0.197758325022f,  0.154224604789f,  0.094717832646f,
     0.034320769178f, -0.013153301537f, -0.039203309748f, -0.042637874109f,
    -0.028965787341f, -0.007656470131f,  0.011564169382f,  0.021951235065f,
     0.021494659597f,  0.012636767098f,  0.000539063909f, -0.009431602741f,
    -0.013752163325f, -0.011720748164f, -0.005202883094f,  0.002613872664f,
     0.008706594219f,  0.011363155076f,  0.010161983649f,  0.010051920210f,
     0.000861074040f
  };
}
class InputDsp::Impl {
public:
    std::array<float,49> filter{};
    unsigned phase = 0;
    std::array<float,4096> fftInput{};
    std::array<fftwf_complex,2049> fftOutput{};
    fftwf_plan plan;
    bool clipped=false;
    double inputPower=0;
    std::size_t inputCount=0;
    float sample(float raw,float gain) {
        if(!std::isfinite(raw))raw=0;
        const float scaled=raw*gain;
        clipped|=std::abs(raw)>=.999f||std::abs(scaled)>=.999f;
        const float value=std::clamp(scaled,-1.0f,1.0f);
        inputPower+=value*value;++inputCount;return value;
    }
    Impl() {
        std::lock_guard lock(fftw_mutex);
        plan = fftwf_plan_dft_r2c_1d(4096, fftInput.data(), fftOutput.data(), FFTW_ESTIMATE);
        if (!plan) throw std::runtime_error("Cannot create spectrum FFT");
    }
    ~Impl() { std::lock_guard lock(fftw_mutex); fftwf_destroy_plan(plan); }
};
InputDsp::InputDsp() : impl_(std::make_unique<Impl>()) {}
InputDsp::~InputDsp() = default;
std::vector<std::int16_t> InputDsp::downsample(std::span<const float> input,float gainDb) {
    const float gain=std::pow(10.0f,std::clamp(gainDb,-24.0f,24.0f)/20);
    std::vector<std::int16_t> result; result.reserve(input.size()/4 + 1);
    for (const float value : input) {
        std::move(impl_->filter.begin()+1, impl_->filter.end(), impl_->filter.begin());
        impl_->filter.back() = impl_->sample(value,gain);
        if (++impl_->phase != 4) continue;
        impl_->phase = 0;
        float sum = 0; for (std::size_t i=0;i<49;++i) sum += lowpass[i]*impl_->filter[i];
        result.push_back(static_cast<std::int16_t>(std::clamp(std::lround(sum*32767), -32768L, 32767L)));
    }
    return result;
}
std::vector<std::int16_t> InputDsp::convert12k(std::span<const float> input,float gainDb) {
    const float gain=std::pow(10.0f,std::clamp(gainDb,-24.0f,24.0f)/20);
    std::vector<std::int16_t> result;result.reserve(input.size());
    for(float raw:input)result.push_back(static_cast<std::int16_t>(std::clamp(std::lround(impl_->sample(raw,gain)*32767),-32768L,32767L)));
    return result;
}
SpectrumFrame InputDsp::spectrum(std::span<const std::int16_t> input) {
    SpectrumFrame result; result.db.resize(2049, -120);
    const std::size_t count = std::min(input.size(), impl_->fftInput.size());
    const auto tail = input.last(count);
    double rms = 0;
    impl_->fftInput.fill(0);
    for (std::size_t i=0;i<count;++i) {
        const float value = tail[i]/32768.0f;
        rms += value*value;
        impl_->fftInput[i] = value * (.5f - .5f*std::cos(2*std::numbers::pi_v<float>*i/4095));
    }
    result.rmsDbfs = count ? 10*std::log10(std::max(rms/count, 1e-12)) : -120;
    if(impl_->inputCount)result.rmsDbfs=10*std::log10(std::max(impl_->inputPower/impl_->inputCount,1e-12));
    result.clipped=impl_->clipped;impl_->clipped=false;impl_->inputPower=0;impl_->inputCount=0;
    fftwf_execute(impl_->plan);
    for (std::size_t i=0;i<result.db.size();++i) {
        const auto& value = impl_->fftOutput[i];
        const float power = (value[0]*value[0]+value[1]*value[1])/(1024.0f*1024.0f);
        result.db[i] = 10*std::log10(std::max(power, 1e-12f));
    }
    return result;
}
int symbolSamples(Speed speed) {
    switch(speed) { case Speed::Normal:return 1920; case Speed::Fast:return 1200; case Speed::Turbo:return 600; case Speed::Slow:return 3840; case Speed::Ultra:return 384; }
    throw std::invalid_argument("Invalid speed");
}
int startDelayMs(Speed speed) {
    switch(speed) { case Speed::Normal:case Speed::Slow:return 500; case Speed::Fast:return 200; case Speed::Turbo:case Speed::Ultra:return 100; }
    throw std::invalid_argument("Invalid speed");
}
int framesNeeded(Speed speed){return 79*symbolSamples(speed)+6000+startDelayMs(speed)*12;}
std::vector<float> modulate(const WireFrame& frame, Speed speed, int offsetHz, double attenuationDb) {
    if (offsetHz < 0 || offsetHz > 5000 || attenuationDb > 0 || attenuationDb < -60)
        throw std::invalid_argument("Invalid audio modulation settings");
    const auto samplesPerSymbol = symbolSamples(speed)*4;
    std::vector<float> audio(static_cast<std::size_t>(samplesPerSymbol)*79);
    const double spacing = 12000.0/symbolSamples(speed);
    double phase = 0, amplitude = std::pow(10, attenuationDb/20);
    const auto fadeStart = static_cast<std::size_t>((79-.017)*samplesPerSymbol);
    for (std::size_t i=0;i<audio.size();++i) {
        const int tone = frame.tones[i/samplesPerSymbol];
        if (tone < 0 || tone > 7) throw std::invalid_argument("Invalid JS8 tone");
        phase += 2*std::numbers::pi*(offsetHz + tone*spacing)/48000;
        if (phase > 2*std::numbers::pi) phase -= 2*std::numbers::pi;
        if (i > fadeStart) amplitude *= .98;
        audio[i] = static_cast<float>(amplitude*std::sin(phase));
    }
    return audio;
}
}
