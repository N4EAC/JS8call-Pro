// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/MapLayers.h"
#include <cmath>
#include <numbers>
#include <algorithm>
namespace js8pro {
std::string StreetTile::key() const{return std::to_string(z)+"/"+std::to_string(x)+"/"+std::to_string(y);}
double mapMercator(double latitude){const double r=std::clamp(latitude,-85.05112878,85.05112878)*std::numbers::pi/180;return (1-std::asinh(std::tan(r))/std::numbers::pi)/2;}
double mapLatitude(double y,int z){return std::atan(std::sinh(std::numbers::pi*(1-2*y/std::ldexp(1.,z))))*180/std::numbers::pi;}
std::vector<StreetTile> visibleStreetTiles(MapView view,int width,int height){
    if(width<1||height<1||!std::isfinite(view.span)||view.span<=0)return {};
    int z=std::min(19,int(std::floor(std::log2(360.*width/view.span/256))));if(z<6)return {};const int n=1<<z;const double left=view.lon-view.span/2,right=view.lon+view.span/2,half=view.span*height/width/2;
    const int x0=int(std::floor((left+180)/360*n)),x1=int(std::floor((right+180)/360*n));const int y0=std::clamp(int(std::floor(mapMercator(view.lat+half)*n)),0,n-1),y1=std::clamp(int(std::floor(mapMercator(view.lat-half)*n)),0,n-1);
    std::vector<StreetTile> out;for(int y=y0;y<=y1&&out.size()<48;++y)for(int x=x0;x<=x1&&out.size()<48;++x)out.push_back({z,(x%n+n)%n,y,double(x)*360/n-180,double(x+1)*360/n-180,mapLatitude(y,z),mapLatitude(y+1,z)});return out;
}
std::string mapLocator(GeoPoint p,int pairs){
    if(!std::isfinite(p.lon)||!std::isfinite(p.lat))return {};pairs=std::clamp(pairs,1,4);double lon=std::fmod(p.lon+180,360.);if(lon<0)lon+=360;double lat=std::clamp(p.lat+90,0.,179.999999999);double dx=360,dy=180;std::string out;
    for(int i=0;i<pairs;++i){const bool letter=i%2==0;const int count=i==0?18:letter?24:10;dx/=count;dy/=count;const int x=std::clamp(int(lon/dx),0,count-1),y=std::clamp(int(lat/dy),0,count-1);out+=char((letter?'A':'0')+x);out+=char((letter?'A':'0')+y);lon-=x*dx;lat-=y*dy;}return out;
}
}
