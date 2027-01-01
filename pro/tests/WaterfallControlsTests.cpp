// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/WaterfallControls.h"
#include "core/Appearance.h"
#include "import/OriginalImport.h"
#include "JS8Submode.hpp"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>
using namespace js8pro;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
// Literal CPlotter::wheelEvent expression, followed by Pro's existing 0..5000
// passband limit. Exercise off-grid negative movement (1735 -> 1720, not 1730).
void wheel(){
    struct Sample{int offset,coarseUp,coarseDown,fineUp,fineDown;};
    for(const auto sample:{Sample{0,10,0,1,0},Sample{1,10,0,2,0},Sample{9,10,0,10,8},Sample{10,20,0,11,9},Sample{1730,1740,1720,1731,1729},Sample{1735,1740,1720,1736,1734},Sample{1739,1740,1720,1740,1738},Sample{4999,5000,4980,5000,4998},Sample{5000,5000,4990,5000,4999}}){
        for(int magnitude:{1,120,480}){
            check(waterfallWheelOffset(sample.offset,magnitude,false)==sample.coarseUp&&waterfallWheelOffset(sample.offset,-magnitude,false)==sample.coarseDown,"coarse wheel disagrees with upstream reference cases");
            check(waterfallWheelOffset(sample.offset,magnitude,true)==sample.fineUp&&waterfallWheelOffset(sample.offset,-magnitude,true)==sample.fineDown,"fine wheel or sign-only handling disagrees with upstream reference cases");
        }
        check(waterfallWheelOffset(sample.offset,0,false)==sample.offset,"zero wheel motion retuned");
    }
}

void filter(){
    OfflineEngine engine;Station station(engine);UiPreferences ui;
    check(station.state().filterWidthHz==2000&&station.state().filterEnabled&&!ui.filterFollow&&ui.filterCenter==1500&&ui.filterOpacity==50,"new-profile filter defaults differ from upstream");
    for(const auto& selected:modes){
        const int original=JS8::Submode::bandwidth(int(selected.speed))+2*JS8::Submode::rxThreshold(int(selected.speed));
        check(minimumFilterWidth(selected.speed)==original,"minimum width differs from actual upstream submode implementation");
        station.dispatch({Operation::SetSpeed,int(selected.speed)});check(station.dispatch({Operation::SetFilterWidth,original}).ok&&station.state().filterWidthHz==original,"mode minimum rejected");check(!station.dispatch({Operation::SetFilterWidth,original-1}).ok&&!station.dispatch({Operation::SetFilterWidth,5001}).ok,"invalid filter width accepted");
        std::vector<int> expected;for(int width:{25,50,75,100,250,500,750,1000,1500,2000})if(width>=original)expected.push_back(width);check(filterWidthPresets(selected.speed)==expected,"quick widths differ from upstream menu");
    }
    station.dispatch({Operation::SetSpeed,int(Speed::Slow)});station.dispatch({Operation::SetFilterWidth,45});station.dispatch({Operation::SetSpeed,int(Speed::Turbo)});check(station.state().filterWidthHz==224,"speed change did not expand a too-narrow filter");station.dispatch({Operation::SetSpeed,int(Speed::Slow)});check(station.state().filterWidthHz==224,"slower speed shrank the selected width");station.dispatch({Operation::SetFilterWidth,3000});station.dispatch({Operation::SetSpeed,int(Speed::Turbo)});check(station.state().filterWidthHz==3000,"mode change reset a wider saved width");
    QTemporaryDir temp;const auto path=temp.path()+"/original.ini";{QSettings ini(path,QSettings::IniFormat);ini.setValue("Configuration/MyCall","N0CALL");ini.setValue("Common/SubMode",4);ini.setValue("WideGraph/FilterWidth",50);ini.setValue("WideGraph/FilterEnabled",false);ini.setValue("WideGraph/FilterOpacityPercent",0);ini.sync();}
    const auto imported=inspectOriginal(path.toStdString());check(imported.values.at("console/speed")=="4"&&imported.values.at("console/filterWidthHz")=="50"&&imported.values.at("console/filterEnabled")=="0"&&imported.values.at("ui/filterOpacity")=="0","valid narrow Slow filter or explicit disabled/transparent preferences lost on import");
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{const std::string part=argc>1?argv[1]:"all";if(part=="wheel"||part=="all")wheel();if(part=="filter"||part=="all")filter();std::cout<<"Waterfall controls "<<part<<": PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
