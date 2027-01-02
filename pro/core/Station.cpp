// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Station.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace js8pro {
const Mode& mode(Speed speed) {
    for (const auto& entry : modes) if (entry.speed == speed) return entry;
    throw std::invalid_argument("Unsupported JS8 speed");
}
Speed speedOrNormal(int id){for(const auto& entry:modes)if(int(entry.speed)==id)return entry.speed;return Speed::Normal;}
int minimumFilterWidth(Speed speed){const auto& selected=mode(speed);return selected.bandwidthHz+2*selected.receiveThresholdHz;}

Result OfflineEngine::execute(const Command&) {
    return {false, "Radio engine is not connected in this build."};
}

namespace {
std::string normalized(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return text;
}
bool validGrid(std::string_view grid) {
    if (grid.empty()) return true; // configuring a station is optional in the shell
    if (grid.size()<4 || grid.size()>12 || grid.size()%2) return false;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        const bool digit = (i / 2) % 2 == 1;
        if (digit ? (grid[i] < '0' || grid[i] > '9')
                  : (grid[i] < 'A' || grid[i] > (i < 2 ? 'R' : 'X'))) return false;
    }
    return true;
}
}

Result Station::configure(StationSettings settings) {
    settings.callsign = normalized(std::move(settings.callsign));
    settings.grid = normalized(std::move(settings.grid));
    if (!validGrid(settings.grid)) return {false, "Enter an even-length Maidenhead grid of 4–12 characters (for example EM73AA)."};
    if (!settings.callsign.empty() &&
        (settings.callsign.size() > 20 || settings.callsign.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") != std::string::npos))
        return {false, "Callsign may contain letters, digits and / (maximum 20 characters)."};
    state_.settings = std::move(settings);
    return {true, "Station settings saved."};
}

void Station::confirmDial(std::int64_t hz) {
    if (hz >= 1 && hz <= 100000000000LL) state_.requestedDialHz = hz;
}

Result Station::dispatch(const Command& command) {
    const auto inRange = [&](std::int64_t low, std::int64_t high) { return command.number >= low && command.number <= high; };
    switch (command.operation) {
    case Operation::SetDial:
        if (!inRange(1, 100000000000LL)) return {false, "Dial frequency is out of range."};
        if (engine_.available()) {
            const auto result = engine_.execute(command);
            if (!result.ok) return result;
            state_.requestedDialHz = command.number;
            return result;
        }
        state_.requestedDialHz = command.number; break;
    case Operation::SetOffset:
        if (!inRange(0, 5000)) return {false, "Offset must be between 0 and 5000 Hz."};
        state_.offsetHz = static_cast<int>(command.number); break;
    case Operation::SetDrift:
        if (!inRange(-30000, 30000)) return {false, "Time drift must be between -30000 and 30000 ms."};
        state_.driftMs = static_cast<int>(command.number); break;
    case Operation::SetSpeed: {
        const auto found = std::find_if(modes.begin(), modes.end(), [&](const Mode& m) { return static_cast<int>(m.speed) == command.number; });
        if (found == modes.end()) return {false, "Unsupported JS8 speed."};
        state_.speed = found->speed;state_.filterWidthHz=std::max(state_.filterWidthHz,minimumFilterWidth(state_.speed));break;
    }
    case Operation::SetDraft: state_.draft = command.text; break;
    case Operation::SetFilter: state_.filterEnabled = command.number != 0; break;
    case Operation::SetFilterWidth:
        if (!inRange(minimumFilterWidth(state_.speed), 5000)) return {false, "Filter width must fit the selected JS8 speed (minimum "+std::to_string(minimumFilterWidth(state_.speed))+" Hz; maximum 5000 Hz)."};
        state_.filterWidthHz = static_cast<int>(command.number); break;
    case Operation::Halt:
        // Always reach the adapter, including when it reports itself unavailable.
        engine_.halt();
        return {true, engine_.available() ? "Halt requested." : "Halt requested. Radio engine is not connected."};
    case Operation::Send:
        if (state_.draft.find_first_not_of(" \t\r\n") == std::string::npos) return {false, "Compose a message first."};
        if (state_.settings.callsign.empty() || state_.settings.grid.empty()) return {false, "Set your callsign and grid before transmitting."};
        if (!engine_.available()) return {false, "Radio engine is not connected in this build."};
        return engine_.execute({Operation::Send, 0, state_.draft});
    default:
        if (!engine_.available()) return {false, "Radio engine is not connected in this build."};
        return engine_.execute(command);
    }
    return {true, "Local setting updated; no radio command was sent."};
}
} // namespace js8pro
