// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace js8pro {
std::string formatDial(std::int64_t hz);
// Accept grouped MHz displays or integral Hz; never round away a fractional Hz.
std::optional<std::int64_t> parseDial(std::string_view text);
struct FrequencyPreset {std::string name;std::int64_t dialHz;int region=0;};
std::vector<FrequencyPreset> frequencyPresets(const std::string& csv={});
std::string defaultFrequencyCsv();
std::vector<FrequencyPreset> withGhostNetPresets(std::vector<FrequencyPreset>);
std::vector<FrequencyPreset> frequenciesForRegion(std::vector<FrequencyPreset>,int);
std::string bandForFrequency(std::int64_t);
}
