// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/MessageEngine.h"
#include <map>
#include <optional>
namespace js8pro {
struct TransmitEvent;
struct GeoPoint{double lon=0,lat=0;};
std::optional<GeoPoint> gridLocation(const std::string&);
struct MapStation{std::string call,grid;GeoPoint location;bool located=false,contact=false,heartbeat=false,cq=false;std::int64_t seen=0;std::uint64_t messageId=0;};
struct MapView{double lon=0,lat=0,span=360;};
class StationMap {
public:
    bool enabled=true,autoZoom=true,manual=false,streets=true,gridLayer=false,timezones=false;int theme=1;
    std::string tileUrl="https://tile.openstreetmap.org/{z}/{x}/{y}.png";
    std::string ownCall,ownGrid;
    std::map<std::string,MapStation> stations;
    std::optional<GeoPoint> focus;std::int64_t focusUntil=0;std::uint64_t revision=0;
    void identity(std::string call,std::string grid);
    void receive(const Activity&,std::int64_t now);
    void transmitted(const TransmitEvent&);
    void contacted(const std::string&,std::int64_t now);
    void clear();void overview();void setAutomatic(bool);
    void tick(std::int64_t now);
    MapView fitted(double aspect) const;
private:
    void enforceLimit();
};
}
