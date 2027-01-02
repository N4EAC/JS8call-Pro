// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace js8pro {

// Match upstream Varicode::SubmodeType; these values are deliberately sparse.
enum class Speed : int { Normal = 0, Fast = 1, Turbo = 2, Slow = 4, Ultra = 8 };
struct Mode {
    Speed speed;
    std::string_view name;
    int periodSeconds;
    int bandwidthHz;
    bool heartbeat;
    int receiveThresholdHz=10; // Upstream JS8::Submode receive association threshold.
};
inline constexpr std::array<Mode, 5> modes{{
    {Speed::Normal, "Normal", 15, 50, true},
    {Speed::Fast, "Fast", 10, 80, true, 16},
    {Speed::Turbo, "Turbo (40)", 6, 160, false, 32},
    {Speed::Slow, "Slow", 30, 25, true},
    {Speed::Ultra, "Ultra (60)", 4, 250, false, 50},
}};
const Mode& mode(Speed speed);
Speed speedOrNormal(int id);
int minimumFilterWidth(Speed speed);

struct BandPreset { std::string_view name; std::int64_t dialHz; };
// Upstream FrequencyList.cpp default_frequency_list, in its original order.
inline constexpr std::array<BandPreset, 11> bands{{
    {"160 m", 1842000}, {"80 m", 3578000}, {"40 m", 7078000},
    {"30 m", 10130000}, {"20 m", 14078000}, {"17 m", 18104000},
    {"15 m", 21078000}, {"12 m", 24922000}, {"10 m", 28078000},
    {"6 m", 50318000}, {"2 m", 144178000},
}};

inline constexpr const char* defaultStationStatus="IDLE <MYIDLE> VERSION <MYVERSION>";
struct StationSettings {
    std::string callsign;
    std::string grid;
    std::string info;
    std::string status=defaultStationStatus;
    bool operator==(const StationSettings&) const=default;
};

struct StationState {
    StationSettings settings;
    std::int64_t requestedDialHz = 14078000; // a local target, not CAT telemetry
    int offsetHz = 1500;
    int driftMs = 0;
    Speed speed = Speed::Normal;
    std::string draft;
    bool filterEnabled = true;
    int filterWidthHz = 2000;
};

enum class Operation {
    SetDial, SetOffset, SetDrift, SetSpeed, SetDraft, SetFilter, SetFilterWidth,
    Monitor, EnableTransmitter, Tune, Spot, AutoReply, Heartbeat, HeartbeatAck,
    MultiDecode, RepeatCq, HeartbeatMode, Send, Halt
};
struct Command {
    Operation operation;
    std::int64_t number = 0;
    std::string text{};
};
struct Result {
    bool ok;
    std::string message;
};

// Future audio/rig/modem adapter boundary. No wx or Qt types cross it.
class Engine {
public:
    virtual ~Engine() = default;
    virtual bool available() const noexcept = 0;
    virtual Result execute(const Command& command) = 0;
    virtual void halt() noexcept = 0;
};
class OfflineEngine final : public Engine {
public:
    bool available() const noexcept override { return false; }
    Result execute(const Command&) override;
    void halt() noexcept override {}
};

class Station {
public:
    explicit Station(Engine& engine) : engine_(engine) {}
    const StationState& state() const noexcept { return state_; }
    bool engineAvailable() const noexcept { return engine_.available(); }
    Result dispatch(const Command& command);
    Result configure(StationSettings settings);
    void confirmDial(std::int64_t hz);
private:
    Engine& engine_;
    StationState state_;
};
} // namespace js8pro
