// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <optional>
#include <cstdint>
namespace js8pro {
struct WeatherQuery { std::string location;int day=0;bool windOnly=false; };
std::optional<WeatherQuery> parseWeatherQuery(const std::string& text,const std::string& defaultGrid);
struct WeatherReplyRequest {
    std::uint64_t id=0,generation=0;
    WeatherQuery query;
    std::string sender,stationCall;
    std::int64_t dialHz=0,expiresMs=0;
};
}
