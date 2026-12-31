// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <deque>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace js8pro {
// Mono frames at 48 kHz. Caller serializes access. Retain a bounded reserve
// for servers that deliver several overdue TX_CHRONO requests in one burst.
class TxAudioBuffer {
public:
    static constexpr std::size_t capacity = 32768;
    static constexpr std::size_t prefill = 16384;
    void clear() { samples_.clear(); started_=false; }
    bool empty() const { return samples_.empty(); }
    std::size_t size() const { return samples_.size(); }
    void append(std::span<const float> samples) {
        if(samples.size()>capacity-size())throw std::length_error("TCI TX buffer capacity exceeded.");
        samples_.insert(samples_.end(),samples.begin(),samples.end());
    }
    // An empty result before priming means idle silence. Once started, never
    // splice silence into a waveform: report starvation and release PTT.
    std::vector<float> take(std::size_t frames,bool draining) {
        if(frames==0||frames>4096)throw std::invalid_argument("Invalid TCI TX request size.");
        if(!started_&&!draining&&size()<std::max(prefill,frames))return {};
        if(started_&&!draining&&size()<frames)throw std::runtime_error("TCI TX underrun: requested "+std::to_string(frames)+" frames, queued "+std::to_string(size())+".");
        const auto count=std::min(frames,size());
        std::vector<float> result;result.reserve(count);
        for(std::size_t i=0;i<count;++i){result.push_back(samples_.front());samples_.pop_front();}
        if(count)started_=true;
        return result;
    }
private:
    std::deque<float> samples_;
    bool started_=false;
};
}
