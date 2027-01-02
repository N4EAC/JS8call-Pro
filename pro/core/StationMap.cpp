// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/StationMap.h"
#include "messaging/Messaging.h"
#include "engine/RadioEngine.h"
#include "core/upstream/Maidenhead.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
namespace js8pro {
std::optional<GeoPoint> gridLocation(const std::string& input){
    std::u16string grid;for(unsigned char c:input)grid+=char16_t(std::toupper(c));if(!Maidenhead::valid(QStringView(grid.data(),grid.size())))return {};
    GeoPoint p{-180,-90};double dx=360,dy=180;
    for(unsigned i=0;i<grid.size()/2;++i){const bool letters=i%2==0;const int count=i==0?18:letters?24:10;dx/=count;dy/=count;p.lon+=(grid[i*2]-(letters?'A':'0'))*dx;p.lat+=(grid[i*2+1]-(letters?'A':'0'))*dy;}
    p.lon+=dx/2;p.lat+=dy/2;return p;
}
void StationMap::identity(std::string call,std::string grid){
    if(call==ownCall&&grid==ownGrid)return;
    if(baseCall(call)!=baseCall(ownCall)){for(auto& [name,s]:stations)s.contact=false;focus.reset();focusUntil=0;}
    ownCall=std::move(call);ownGrid=std::move(grid);
    if(!ownCall.empty())std::erase_if(stations,[&](const auto& item){return baseCall(item.first)==baseCall(ownCall);});
    ++revision;
}
void StationMap::enforceLimit(){
    while(stations.size()>1000){auto oldest=std::min_element(stations.begin(),stations.end(),[](const auto& x,const auto& y){return x.second.seen<y.second.seen;});stations.erase(oldest);}
}
void StationMap::receive(const Activity& a,std::int64_t now){
    if(!enabled||a.transmitted||a.replay||a.missingFrame||!a.sequenceValid||!a.checksumValid||!validCallsign(a.from)||baseCall(a.from)==baseCall(ownCall))return;
    const auto stamp=a.lastUtcMs?a.lastUtcMs:a.utcMs;auto& s=stations[a.from];const bool older=stamp<s.seen;const bool fresh=!older&&(s.messageId!=a.messageId||s.seen!=stamp);s.call=a.from;
    if((!older||!s.located)&&!a.grid.empty())if(auto point=gridLocation(a.grid)){s.grid=a.grid;s.location=*point;s.located=true;}
    if(!older){s.seen=stamp;if(a.complete){s.heartbeat=a.command==" HEARTBEAT"||a.command==" HB"||a.command==" HEARTBEAT SNR";s.cq=a.command==" CQ";}}
    if(a.complete&&!ownCall.empty()&&(a.to==ownCall||a.to==baseCall(ownCall)))s.contact=true;
    if(a.complete&&fresh){s.messageId=a.messageId;if(s.located&&autoZoom&&!manual){focus=s.location;focusUntil=now+4000;}}
    enforceLimit();++revision;
}
void StationMap::transmitted(const TransmitEvent& tx){if(tx.state=="Transmitting"&&!tx.displayText.empty())contacted(tx.recipient,tx.utcMs);}
void StationMap::contacted(const std::string& call,std::int64_t now){
    if(!enabled||!validCallsign(call)||baseCall(call)==baseCall(ownCall))return;
    auto& s=stations[call];s.call=call;s.contact=true;s.seen=std::max(s.seen,now);enforceLimit();++revision;
}
void StationMap::clear(){stations.clear();focus.reset();focusUntil=0;++revision;}
void StationMap::overview(){manual=false;focus.reset();focusUntil=0;++revision;}
void StationMap::setAutomatic(bool value){autoZoom=value;overview();}
void StationMap::tick(std::int64_t now){if(focus&&now>=focusUntil){focus.reset();focusUntil=0;++revision;}}
MapView StationMap::fitted(double aspect) const {
    aspect=std::max(.1,aspect);if(focus&&autoZoom&&!manual)return {focus->lon,focus->lat,std::max(12.,12.*aspect)};
    std::vector<double> longitudes;double bottom=90,top=-90;
    const auto add=[&](GeoPoint p){longitudes.push_back(p.lon<0?p.lon+360:p.lon);bottom=std::min(bottom,p.lat);top=std::max(top,p.lat);};
    if(auto p=gridLocation(ownGrid))add(*p);for(const auto& [call,s]:stations)if(s.located)add(s.location);
    if(longitudes.empty())return {};
    std::sort(longitudes.begin(),longitudes.end());double gap=-1,start=0;
    for(unsigned i=0;i<longitudes.size();++i){const double next=i+1<longitudes.size()?longitudes[i+1]:longitudes[0]+360;const double g=next-longitudes[i];if(g>gap){gap=g;start=std::fmod(next,360.);}}
    double lon=std::remainder(start+(360-gap)/2,360.);return {lon,(bottom+top)/2,std::clamp(std::max({20.,(360-gap)*1.25,(top-bottom)*aspect*1.25}),20.,std::max(360.,180.*aspect))};
}
}
