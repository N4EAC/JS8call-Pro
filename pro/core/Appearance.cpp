// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Appearance.h"
#include <cmath>
#include <algorithm>
#include <charconv>
#include <cstdio>
namespace js8pro {
const Palette& palette(UiTheme theme) {
    static constexpr Palette light{
        {242,243,245},{255,255,255},{246,248,250},{28,33,40},{70,82,98},{89,102,119},{163,174,188},
        {252,253,254},{230,233,237},{25,105,202},{12,78,163},{186,53,49},{150,35,33}};
    static constexpr Palette dark{
        {30,35,44},{19,24,32},{27,34,44},{235,241,248},{185,198,214},{169,185,204},{87,106,130},
        {51,63,79},{38,48,63},{25,105,202},{12,78,163},{186,53,49},{150,35,33}};
    static constexpr Palette gray{
        {70,74,81},{51,55,62},{61,65,72},{246,247,249},{220,224,230},{184,191,202},{139,150,165},
        {88,95,107},{66,72,83},{25,105,202},{12,78,163},{186,53,49},{150,35,33}};
    return theme==UiTheme::Gray?gray:theme==UiTheme::Dark?dark:light;
}
const char* themeName(UiTheme theme){return theme==UiTheme::Gray?"GRAY":theme==UiTheme::Dark?"DARK":"LIGHT";}
UiTheme parseTheme(const std::string& name){return name=="GRAY"?UiTheme::Gray:name=="DARK"?UiTheme::Dark:UiTheme::Light;}
UiPreferences normalizedPreferences(UiPreferences p){p.region=std::clamp(p.region,0,3);p.receivePoints=std::clamp(p.receivePoints,8,28);p.sendPoints=std::clamp(p.sendPoints,8,28);p.activityPoints=std::clamp(p.activityPoints,8,28);p.waterfallStart=std::clamp(p.waterfallStart,0,4900);p.waterfallEnd=std::clamp(p.waterfallEnd,p.waterfallStart+100,5000);p.waterfallAverage=std::clamp(p.waterfallAverage,1,50);p.spectrumPercent=std::clamp(p.spectrumPercent,10,80);p.waterfallGain=std::clamp(p.waterfallGain,-50,50);p.waterfallZero=std::clamp(p.waterfallZero,-50,50);p.spectrumGain=std::clamp(p.spectrumGain,-50,50);p.spectrumZero=std::clamp(p.spectrumZero,-50,50);p.spectrumMode=std::clamp(p.spectrumMode,0,2);p.spectrumSmoothing=std::clamp(p.spectrumSmoothing,1,7);p.waterfallFps=std::clamp(p.waterfallFps,1,100);p.binsPerPixel=std::clamp(p.binsPerPixel,0,1000);p.qsyCenter=std::clamp(p.qsyCenter,500,5000);p.filterCenter=std::clamp(p.filterCenter,120,4880);p.filterOpacity=std::clamp(p.filterOpacity,0,100);p.autoSyncStopAfter=std::clamp(p.autoSyncStopAfter,0,1024);return p;}
std::string colorHex(Rgb color){char text[8];std::snprintf(text,sizeof text,"#%02x%02x%02x",color.r,color.g,color.b);return text;}
Rgb highlightColor(const UiPreferences& prefs,unsigned kind){
    if(kind>=4)return palette(prefs.theme).text;
    const bool dark=prefs.theme!=UiTheme::Light;const auto& selected=dark?prefs.darkHighlights:prefs.lightHighlights;
    static constexpr Rgb light[]={{20,115,64},{173,27,40},{120,65,0},{90,55,155}},darkColors[]={{102,222,158},{255,115,124},{255,209,98},{190,165,255}};
    Rgb result=dark?darkColors[kind]:light[kind];const auto& text=selected[kind];
    if(text.size()==7&&text[0]=='#'){unsigned value=0;const auto parsed=std::from_chars(text.data()+1,text.data()+7,value,16);if(parsed.ec==std::errc{}&&parsed.ptr==text.data()+7)result={static_cast<unsigned char>(value>>16),static_cast<unsigned char>(value>>8),static_cast<unsigned char>(value)};}
    if(prefs.theme==UiTheme::Gray)while(contrast(result,palette(prefs.theme).field)<4.5||contrast(result,palette(prefs.theme).alternate)<4.5){
        if(result.r==255&&result.g==255&&result.b==255)break;
        result={static_cast<unsigned char>(std::min(255,int(result.r)+4)),static_cast<unsigned char>(std::min(255,int(result.g)+4)),static_cast<unsigned char>(std::min(255,int(result.b)+4))};
    }
    return result;
}
double contrast(Rgb a, Rgb b) {
    const auto luminance = [](Rgb c) {
        const auto channel = [](unsigned char value) {
            const double v = value/255.0; return v <= .04045 ? v/12.92 : std::pow((v+.055)/1.055, 2.4);
        };
        return .2126*channel(c.r)+.7152*channel(c.g)+.0722*channel(c.b);
    };
    const auto x = luminance(a), y = luminance(b);
    return (std::max(x,y)+.05)/(std::min(x,y)+.05);
}
}
