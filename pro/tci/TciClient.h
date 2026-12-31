// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "rig/RigController.h"
#include <span>
#include <stop_token>

namespace js8pro {
inline constexpr int tciRigModel = 1000000000;
struct TciAudioBlock { std::vector<float> samples; bool discontinuity = false; };
class TciClient {
public:
    TciClient();
    ~TciClient();
    void connect(const std::string& endpoint,int receiver);
    void disconnect() noexcept;
    RigReading reading() const;
    void setDial(std::int64_t,bool tx = false);
    void setMode(RigMode);
    void setSplit(bool);
    void setPtt(bool,bool tciAudio);
    void startAudio();
    void stopAudio();
    TciAudioBlock receive(std::stop_token);
    void startTransmitAudio();
    void writeTransmitAudio(std::span<const float>);
    void drainTransmitAudio();
    void abortTransmitAudio() noexcept;
    std::string transmitDiagnostics() const;
private:
    class Impl;
    std::shared_ptr<Impl> impl_;
};
std::unique_ptr<RigBackend> makeRadioBackend(std::shared_ptr<TciClient>);
}
