// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace js8pro {
struct TciWrite {
    bool binary = false;
    std::vector<std::uint8_t> data;
    std::uint64_t epoch = 0;
    std::size_t sourceFrames = 0, frames = 0;
    double power = 0, peak = 0;
    std::chrono::steady_clock::time_point requestedAt{};
};

// I/O-thread owned. A shared message keeps the active Beast buffer stable even
// when control commands overtake audio or cancellation removes pending audio.
class TciWriteQueue {
    std::deque<std::shared_ptr<TciWrite>> pending_;
    std::shared_ptr<TciWrite> active_;
public:
    static constexpr std::size_t audioLimit = 64, controlReserve = 16;
    bool push(std::shared_ptr<TciWrite> message) {
        if(pending_.size() >= audioLimit + (message->binary ? 0 : controlReserve)) return false;
        if(message->binary) pending_.push_back(std::move(message));
        else {
            auto first = pending_.begin();
            if(active_) ++first;
            const auto at = std::find_if(first,pending_.end(),[](const auto& item){ return item->binary; });
            pending_.insert(at,std::move(message));
        }
        return true;
    }
    std::shared_ptr<TciWrite> begin() {
        if(active_ || pending_.empty()) return {};
        active_ = pending_.front();
        return active_;
    }
    void complete() { pending_.pop_front(); active_.reset(); }
    void discardAudioBefore(std::uint64_t epoch) {
        std::erase_if(pending_,[&](const auto& item){ return item->binary && item != active_ && item->epoch < epoch; });
    }
    std::size_t size() const { return pending_.size(); }
};
}
