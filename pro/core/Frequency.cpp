// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Frequency.h"
#include "core/Station.h"
#include <stdexcept>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <iomanip>
#include <locale>
#include <sstream>

namespace js8pro {
std::string formatDial(std::int64_t hz) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << hz / 1000000 << '.' << std::setfill('0') << std::setw(3) << (hz / 1000) % 1000
        << ' ' << std::setw(3) << hz % 1000 << " MHz";
    return out.str();
}
std::optional<std::int64_t> parseDial(std::string_view text) {
    std::string value;
    for (const unsigned char c : text) if (!std::isspace(c)) value += static_cast<char>(std::tolower(c));
    bool mhz = value.ends_with("mhz");
    bool hz = !mhz && value.ends_with("hz");
    if (mhz) value.resize(value.size() - 3);
    else if (hz) value.resize(value.size() - 2);
    if (value.empty()) return {};
    const auto dot = value.find('.');
    if (dot != std::string::npos) {
        if (hz || dot == 0 || value.size() - dot - 1 > 6 || dot == value.size() - 1) return {};
        const auto fraction = value.size() - dot - 1;
        value.erase(dot, 1); value.append(6 - fraction, '0'); mhz = false;
    }
    if (value.find_first_not_of("0123456789") != std::string::npos) return {};
    std::int64_t result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || result <= 0) return {};
    if (mhz) {
        if (result > 100000) return {};
        result *= 1000000;
    }
    if (result > 100000000000LL) return {};
    return result;
}
std::vector<FrequencyPreset> frequencyPresets(const std::string& csv) {
    std::vector<FrequencyPreset> result;if(csv.empty()){for(const auto& b:bands)result.push_back({std::string(b.name),b.dialHz});return result;}
    std::istringstream lines(csv);std::string line;int n=0;
    while(std::getline(lines,line)) {
        ++n;if(line.empty()||line.front()=='#')continue;const auto comma=line.find(',');
        const auto extra=comma==std::string::npos?std::string::npos:line.find(',',comma+1);int region=0;if(extra!=std::string::npos){const auto field=line.substr(extra+1);if(field.size()!=1||field[0]<'0'||field[0]>'3')throw std::invalid_argument("Region must be 0, 1, 2 or 3.");region=field[0]-'0';}
        const auto hz=comma==std::string::npos?std::optional<std::int64_t>{}:parseDial(line.substr(comma+1,extra==std::string::npos?std::string::npos:extra-comma-1));
        if(comma==std::string::npos||comma==0||!hz||result.size()>=256)throw std::invalid_argument("Invalid frequency list at line "+std::to_string(n)+". Use label,MHz or label,Hz.");
        result.push_back({line.substr(0,comma),*hz,region});
    }
    if(result.empty())throw std::invalid_argument("Frequency list cannot be empty.");return result;
}
std::vector<FrequencyPreset> withGhostNetPresets(std::vector<FrequencyPreset> values){
    // User-approved 2026-12-30: GhostNet Version 1.5, North America pp.13-14.
    // GN = GhostNet, US = USA; IARU Region 2. No automatic group subscriptions.
    for(const auto& preset:std::vector<FrequencyPreset>{{"GN US 80m",3575000,2},{"GN US 40m",7107000,2},{"GN US 20m",14107000,2}})
        if(std::none_of(values.begin(),values.end(),[&](const auto& value){return value.name==preset.name;}))values.push_back(preset);
    return values;
}
std::vector<FrequencyPreset> frequenciesForRegion(std::vector<FrequencyPreset> values,int region){if(region<0||region>3)throw std::invalid_argument("Invalid IARU region.");if(region)std::erase_if(values,[region](const auto& v){return v.region&&v.region!=region;});return values;}
std::string defaultFrequencyCsv(){std::string text;for(const auto& b:bands)text+=std::string(b.name)+","+formatDial(b.dialHz)+"\n";return text;}
std::string bandForFrequency(std::int64_t hz){
    // ADIF band bounds from upstream Bands.cpp.
    struct Band {const char* name;std::int64_t low,high;};
    static constexpr Band bands[]={{"2190m",136000LL,137000LL},{"630m",472000LL,479000LL},{"560m",501000LL,504000LL},{"160m",1800000LL,2000000LL},{"80m",3500000LL,4000000LL},{"60m",5060000LL,5450000LL},{"40m",7000000LL,7300000LL},{"30m",10000000LL,10150000LL},{"20m",14000000LL,14350000LL},{"17m",18068000LL,18168000LL},{"15m",21000000LL,21450000LL},{"12m",24890000LL,24990000LL},{"10m",28000000LL,29700000LL},{"6m",50000000LL,54000000LL},{"4m",70000000LL,71000000LL},{"2m",144000000LL,148000000LL},{"1.25m",222000000LL,225000000LL},{"70cm",420000000LL,450000000LL},{"33cm",902000000LL,928000000LL},{"23cm",1240000000LL,1300000000LL},{"13cm",2300000000LL,2450000000LL},{"9cm",3300000000LL,3500000000LL},{"6cm",5650000000LL,5925000000LL},{"3cm",10000000000LL,10500000000LL},{"1.25cm",24000000000LL,24250000000LL},{"6mm",47000000000LL,47200000000LL},{"4mm",75500000000LL,81000000000LL},{"2.5mm",119980000000LL,120020000000LL},{"2mm",142000000000LL,149000000000LL},{"1mm",241000000000LL,250000000000LL}};
    for(const auto& b:bands)if(hz>=b.low&&hz<=b.high)return b.name;return "OOB";
}

}
