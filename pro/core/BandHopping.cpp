// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/BandHopping.h"
#include "core/Frequency.h"
#include <algorithm>
#include <tuple>
#include <sstream>
#include <cstdio>
#include <stdexcept>
#include <regex>
namespace js8pro {
int parseHopTime(const std::string& value){std::smatch m;if(!std::regex_match(value,m,std::regex("([0-9]{2}):([0-9]{2})(?::([0-9]{2}))?")))throw std::invalid_argument("UTC time must be HH:MM or HH:MM:SS.");const int h=std::stoi(m[1]),n=std::stoi(m[2]),s=m[3].matched?std::stoi(m[3]):0;if(h>23||n>59||s>59)throw std::invalid_argument("UTC time is outside 00:00:00–23:59:59.");return h*3600+n*60+s;}
std::string hopTime(int seconds){char out[16];std::snprintf(out,sizeof out,"%02d:%02d:%02d",seconds/3600,seconds/60%60,seconds%60);return out;}
std::vector<HopWindow> parseHopSchedule(const std::string& text){std::vector<HopWindow> out;std::istringstream input(text);std::string line;while(std::getline(input,line)){if(line.empty()||line[0]=='#')continue;std::istringstream row(line);std::string start,end,hz,description;if(!std::getline(row,start,',')||!std::getline(row,end,',')||!std::getline(row,hz,','))throw std::invalid_argument("Schedule rows require start,until,frequency,description.");std::getline(row,description);const auto frequency=parseDial(hz);if(!frequency||out.size()>=256)throw std::invalid_argument("Invalid frequency or more than 256 schedule rows.");out.push_back({parseHopTime(start),parseHopTime(end),*frequency,description});}return out;}
std::string hopSchedule(const std::vector<HopWindow>& windows){std::string out;for(const auto& w:windows)out+=hopTime(w.start)+","+hopTime(w.end)+","+std::to_string(w.frequency)+" Hz,"+w.description+"\n";return out;}
std::optional<HopWindow> scheduledHop(std::vector<HopWindow> windows,std::int64_t utcMs){std::stable_sort(windows.begin(),windows.end(),[](const auto& a,const auto& b){return std::tie(a.start,a.end)<std::tie(b.start,b.end);});const auto second=(utcMs/1000%86400+86400)%86400;std::optional<HopWindow> result;for(const auto& w:windows)if(w.start<=w.end?(w.start<=second&&second<=w.end):(second>=w.start||second<=w.end))result=w;return result;}
void BandHopper::dismiss(){if(pending_)handled_=pending_->window.frequency;pending_.reset();}
void BandHopper::reset(){pending_.reset();handled_=0;}
std::optional<BandHopper::Pending> BandHopper::tick(const std::vector<HopWindow>& windows,bool enabled,std::int64_t utc,std::int64_t now,std::int64_t dial,bool busy,bool ready){const auto selected=scheduledHop(windows,utc);if(!enabled||!ready){pending_.reset();return {};}
    if(pending_&&(!selected||selected->frequency!=pending_->window.frequency||dial!=pending_->origin)){if(dial!=pending_->origin)handled_=pending_->window.frequency;pending_.reset();}
    if(busy){if(pending_)pending_->due=now+30000;return pending_;}
    if(selected&&selected->frequency!=dial&&selected->frequency!=handled_&&!pending_)pending_=Pending{*selected,now+30000,dial};return pending_;
}
}
