// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <array>
namespace js8pro {
enum class UiTheme { Light, Dark, Gray };
const char* themeName(UiTheme);
UiTheme parseTheme(const std::string&);
struct UiPreferences {
    UiTheme theme = UiTheme::Light;
    int receivePoints = 12, sendPoints = 12, activityPoints = 11;
    std::string consoleFace="Monaco";
    int region=0;
    std::string frequencies;
    bool connectRigOnStartup=false,txOnConnect=false,restoreDialOnMonitor=false,txQsyAllowed=false,transmitDirected=true,avoidForcedIdentify=false,dynamicInfo=false,resetActivity=false,rxOnStartup=false,spellcheck=true;
    std::string operatorCall,previousMessage;
    bool txPowerMemory=false,tunePowerMemory=false;
    std::string primaryWords,secondaryWords;
    std::array<std::string,4> lightHighlights{},darkHighlights{};

    bool notificationsEnabled=true,notifyCq=false,notifyHeartbeat=false,notifyWorked=false;
    std::array<std::string,7> notificationFiles{};
    std::string notificationDevice;int notificationChannel=0;
    bool showHeartbeats=true,miles=false,notifyNew=false,notifyDirected=false,notifyAck=false,notifyInbox=false,notificationSound=false;
    int bandSort=0,callSort=0;
    bool bandReverse=false,callReverse=false;
    int waterfallStart=350,waterfallEnd=2600,waterfallAverage=1,spectrumPercent=36,waterfallGain=0;
    int waterfallZero=0,spectrumGain=0,spectrumZero=0,spectrumMode=0,spectrumSmoothing=1,waterfallFps=10,binsPerPixel=0,qsyCenter=1500;
    int filterCenter=1500,filterOpacity=50;bool filterFollow=false;
    std::string paletteData;
    bool flatten=false,decodeAttempts=false,enhancedDecoder=false;
    int autoSyncStopAfter=1;
    std::string waterfallPalette;
    std::string eot="♢",mfi="……";
};
struct Rgb { unsigned char r, g, b; };
struct Palette {
    Rgb surface, field, alternate, text, secondary, disabled, border;
    Rgb buttonTop, buttonBottom, primaryTop, primaryBottom, dangerTop, dangerBottom;
};
const Palette& palette(UiTheme);
UiPreferences normalizedPreferences(UiPreferences);
Rgb highlightColor(const UiPreferences&,unsigned kind);
std::string colorHex(Rgb);
double contrast(Rgb foreground, Rgb background);
}
