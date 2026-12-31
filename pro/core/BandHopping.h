// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
#include <optional>
#include <cstdint>
namespace js8pro {
struct HopWindow {int start=0,end=0;std::int64_t frequency=0;std::string description;bool operator==(const HopWindow&)const=default;};
int parseHopTime(const std::string&);
std::string hopTime(int);
std::vector<HopWindow> parseHopSchedule(const std::string&);
std::string hopSchedule(const std::vector<HopWindow>&);
std::optional<HopWindow> scheduledHop(std::vector<HopWindow>,std::int64_t utcMs);
class BandHopper {
public:
    struct Pending {HopWindow window;std::int64_t due=0,origin=0;};
    std::optional<Pending> tick(const std::vector<HopWindow>&,bool enabled,std::int64_t utcMs,std::int64_t monotonicMs,std::int64_t dial,bool busy,bool ready);
    void dismiss();void reset();
    const std::optional<Pending>& pending()const{return pending_;}
private:
    std::optional<Pending> pending_;std::int64_t handled_=0;
};
}
