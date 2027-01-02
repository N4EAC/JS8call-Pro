// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/StationMap.h"
#include "core/ActivityView.h"
#include "core/SlotTiming.h"
#include "engine/Dsp.h"
#include "session/Session.h"
#include "import/OriginalImport.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QSettings>
#include <sndfile.h>
#include <iostream>
#include <cmath>
#include <stdexcept>
using namespace js8pro;
namespace {
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
void modesContract(){
    check(modes.size()==5&&int(Speed::Turbo)==2&&int(Speed::Slow)==4&&int(Speed::Ultra)==8,"persisted mode IDs or mode count changed");
    check(symbolSamples(Speed::Ultra)==384&&startDelayMs(Speed::Ultra)==100&&mode(Speed::Ultra).periodSeconds==4&&mode(Speed::Ultra).bandwidthHz==250&&mode(Speed::Ultra).receiveThresholdHz==50&&minimumFilterWidth(Speed::Ultra)==350&&framesNeeded(Speed::Ultra)==37536,"Android 60 modem parameters differ");
    check(symbolSamples(Speed::Turbo)==600&&mode(Speed::Turbo).periodSeconds==6&&mode(Speed::Turbo).bandwidthHz==160,"Android 40 is no longer existing Turbo");
    check(!mode(Speed::Ultra).heartbeat&&!mode(Speed::Turbo).heartbeat,"upstream high-speed HB gate changed");
    OfflineEngine engine;Station station(engine);check(station.dispatch({Operation::SetSpeed,8}).ok&&station.state().speed==Speed::Ultra,"Ultra rejected");check(!station.dispatch({Operation::SetSpeed,16}).ok&&!station.dispatch({Operation::SetFilterWidth,349}).ok,"mask ID or undersized filter accepted");
    Activity a;a.from="K1ABC";a.speed=Speed::Ultra;a.complete=true;SessionData data;data.calls=data.band=data.transcript={a};check(decodeSession(encodeSession(data)).calls[0].speed==Speed::Ultra,"session loses mode 8");
    MessageStore store;InboxItem item;item.type="UNREAD";item.from="K1ABC";item.to="N0CALL";item.text="TEST";item.speed=Speed::Ultra;const auto id=store.put(item);check(store.message(id)->speed==Speed::Ultra,"inbox loses mode 8");
    QTemporaryDir temp;const auto ini=temp.path()+"/original.ini";{QSettings settings(ini,QSettings::IniFormat);settings.setValue("Configuration/MyCall","N0CALL");settings.setValue("Common/SubMode",8);QVariantMap v;v["submode"]=8;settings.setValue("CallActivity/K1ABC",v);settings.sync();}const auto imported=inspectOriginal(ini.toStdString());check(imported.values.at("console/speed")=="8"&&imported.activity.size()==1&&imported.activity[0].speed==Speed::Ultra,"original settings/history import loses mode 8");
    for(int id:{0,1,2,4,8})check(int(speedOrNormal(id))==id,"known persisted mode lost");check(speedOrNormal(3)==Speed::Normal&&speedOrNormal(16)==Speed::Normal,"unknown mode fallback changed");
}
QJsonObject reference(const std::string& directory){QFile file(QString::fromStdString(directory+"/reference.json"));check(file.open(QIODevice::ReadOnly),"Android fixture absent");return QJsonDocument::fromJson(file.readAll()).object();}
void androidWire(const std::string& dir){
    for(const auto value:reference(dir)["cases"].toArray()){
        const auto c=value.toObject();const auto frames=encodeMessage({c["call"].toString().toStdString(),"EM73",{},{}},c["text"].toString().toStdString(),static_cast<Speed>(c["speed"].toInt()),"N0CALL");const auto golden=c["frames"].toArray();check(frames.size()==golden.size(),"Android/Pro frame counts differ");
        for(unsigned i=0;i<frames.size();++i){const auto expected=golden[i].toObject();check(frames[i].packed==expected["packed"].toString().toStdString()&&frames[i].bits==expected["bits"].toInt(),"Android/Pro packed frame/flags differ");const auto tones=expected["tones"].toArray();for(unsigned j=0;j<79;++j)check(frames[i].tones[j]==tones[j].toInt(),"Android/Pro FSK tones differ");}
    }
}
void androidPcm(const std::string& dir){
    const auto cases=reference(dir)["cases"].toArray();
    for(int id:{2,8}){std::string packed;int bits=0;for(const auto value:cases){const auto c=value.toObject();if(c["speed"].toInt()==id&&c["call"].toString()=="K1ABC"&&c["text"].toString()=="CQ CQ CQ EM73"){const auto f=c["frames"].toArray()[0].toObject();packed=f["packed"].toString().toStdString();bits=f["bits"].toInt();break;}}
        SF_INFO info{};auto* f=sf_open((dir+"/android-1.5-mode-"+std::to_string(id)+".wav").c_str(),SFM_READ,&info);check(f&&info.channels==1&&info.samplerate==12000,"Android PCM fixture invalid");std::vector<short> samples(info.frames);check(sf_readf_short(f,samples.data(),samples.size())==samples.size(),"Android PCM truncated");sf_close(f);
        for(bool enhanced:{false,true}){JS8::Decoder decoder;JS8::DecodeRequest request{samples,id};request.enhanced=enhanced;bool found=false;decoder.decode(request,[&](const JS8::Event::Variant& e){if(const auto* d=std::get_if<JS8::Event::Decoded>(&e))if(d->mode==id&&d->type==bits&&d->data==packed)found=true;});check(found,"Pro cannot decode Android-generated 40/60 PCM");}
    }
}
void exportPcm(const std::string& dir){
    for(auto speed:{Speed::Turbo,Speed::Ultra}){const auto frame=encodeMessage({"K1ABC","EM73",{},{}},"CQ CQ CQ EM73",speed,"N0CALL").front();auto wave=modulate(frame,speed,1500,-12);std::vector<float> cycle(mode(speed).periodSeconds*48000);std::copy(wave.begin(),wave.end(),cycle.begin()+startDelayMs(speed)*48);InputDsp dsp;const auto samples=dsp.downsample(cycle);SF_INFO info{};info.channels=1;info.samplerate=12000;info.format=SF_FORMAT_WAV|SF_FORMAT_PCM_16;auto* f=sf_open((dir+"/pro-mode-"+std::to_string(int(speed))+".wav").c_str(),SFM_WRITE,&info);check(f,"cannot export synthetic Pro PCM");const auto n=sf_writef_short(f,samples.data(),samples.size());sf_close(f);check(n==samples.size(),"PCM export incomplete");}
}
Activity sample(std::string call,std::string grid,std::string command,std::string to="@ALLCALL"){Activity a;a.from=call;a.grid=grid;a.command=command;a.to=to;a.complete=true;a.messageId=3;a.utcMs=a.lastUtcMs=10000;return a;}
void mapRules(){
    auto grid=gridLocation("em73aa");check(grid&&std::abs(grid->lon+85.958333)<.00001&&std::abs(grid->lat-33.020833)<.00001,"grid center conversion incorrect");check(!gridLocation("ZZ99")&&!gridLocation("")&&!gridLocation("EM7"),"invalid locator mapped");
    StationMap map;map.identity("N0CALL/P","EM73");auto hb=sample("K1ABC","FN31"," HEARTBEAT");map.receive(hb,10000);check(map.stations.at("K1ABC").located&&map.stations.at("K1ABC").heartbeat&&!map.stations.at("K1ABC").contact&&map.focusUntil==14000,"HB became a contact or four-second focus missing");map.tick(13999);check(map.focus.has_value(),"focus expired early");map.tick(14000);check(!map.focus,"focus failed to return to overview");map.receive(hb,15000);check(!map.focus,"duplicate decode restarted focus");
    auto cq=sample("K2ABC","QF56"," CQ");map.receive(cq,16000);check(map.stations.at("K2ABC").cq&&!map.stations.at("K2ABC").contact,"CQ flag/link wrong");auto direct=sample("K1ABC",""," SNR","N0CALL");direct.messageId=4;map.receive(direct,17000);check(map.stations.at("K1ABC").contact&&map.stations.at("K1ABC").grid=="FN31","direct base-call contact or previous grid lost");
    map.manual=true;map.autoZoom=false;map.focus.reset();cq.messageId=5;map.receive(cq,20000);check(!map.focus&&map.manual,"decode overrode manual zoom");map.setAutomatic(true);cq.messageId=6;map.receive(cq,21000);check(map.focus&&map.focusUntil==25000&&!map.manual,"auto button failed to exit manual mode");map.enabled=false;map.receive(sample("K3ABC","IO91"," CQ"),22000);map.contacted("K4ABC",22000);check(!map.stations.contains("K3ABC")&&!map.stations.contains("K4ABC"),"disabled map kept collecting");map.enabled=true;auto invalid=sample("K3ABC","IO91"," CQ");invalid.replay=true;map.receive(invalid,23000);invalid.replay=false;invalid.checksumValid=false;map.receive(invalid,23000);check(!map.stations.contains("K3ABC"),"replay/invalid message populated live map");
    map.contacted("W9XYZ",23000);check(map.stations.at("W9XYZ").contact&&!map.stations.at("W9XYZ").located,"unknown grid assigned fabricated position");map.clear();check(map.stations.empty()&&!map.focus,"clear failed");
    map.identity("N0CALL","RJ90");map.autoZoom=false;map.receive(sample("K1ABC","AJ00"," CQ"),24000);const auto view=map.fitted(2);check(view.span<40,"dateline-adjacent stations fit the wrong side of the world");
    map.identity("N0CALL","EM73");map.receive(sample("VK2ABC","QF56"," CQ"),25000);for(double aspect:{.5,1.7,4.}){const auto all=map.fitted(aspect);for(const auto& [call,s]:map.stations)if(s.located)check(std::abs(std::remainder(s.location.lon-all.lon,360.))<=all.span/2+.001&&std::abs(s.location.lat-all.lat)<=all.span/aspect/2+.001,"overview clipped a known station");}
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{check(argc>=2,"Need test case");const std::string part=argv[1];if(part=="modes")modesContract();else if(part=="map")mapRules();else if(part=="wire"&&argc==3)androidWire(argv[2]);else if(part=="pcm"&&argc==3)androidPcm(argv[2]);else if(part=="export"&&argc==3)exportPcm(argv[2]);else throw std::runtime_error("unknown case");std::cout<<part<<": PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
