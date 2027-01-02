// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/StationMap.h"
#include <vector>
namespace js8pro {
struct StreetTile{int z,x,y;double west,east,north,south;std::string key() const;};
double mapMercator(double latitude);
double mapLatitude(double tileY,int zoom);
std::vector<StreetTile> visibleStreetTiles(MapView,int width,int height);
std::string mapLocator(GeoPoint,int pairs);
}
