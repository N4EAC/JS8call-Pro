// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Station.h"
#include "modem/JS8.hpp"
#include <vector>
#include <string>
#include <array>

namespace js8pro {
struct WireFrame {
    std::string packed;
    int bits = 0;
    std::array<int, 79> tones{};
};
struct FrameText {
    std::string text, compound, extra;
    std::vector<std::string> directed;
    std::vector<std::string> grids;
    int frameType = 255;
    bool heartbeat = false, cq = false;
    bool commandBuffered = false;
};
std::vector<WireFrame> encodeMessage(const StationSettings&, std::string_view text, Speed,
                                   std::string_view selected = {},bool forceIdentify=true,bool forceData=false,std::string* recipient=nullptr);
FrameText unpackFrame(const JS8::Event::Decoded&);
std::string receiveFrameLogText(const JS8::Event::Decoded&);
bool validCallsign(std::string_view);
std::string formatSignalReport(int);
std::vector<std::string> parseCallsigns(std::string_view);
std::string normalizedTransmitText(std::string_view);
struct WordAdvice {bool efficient=false;std::vector<std::string> alternatives;};
WordAdvice wordAdvice(std::string_view word,int maximum=5);
struct CommandSpec {std::string token;int code;bool autoreply,buffered;int checksum;};
std::vector<CommandSpec> commandCatalog();
// Validate/remove the upstream CRC suffix for buffered directed messages.
bool validateMessagePayload(std::string_view command, std::string& payload);
}
