// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Messaging.h"
#include "services/Online.h"
#include "core/HelpReferences.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <future>
#include <iostream>
#include <thread>
using namespace js8pro;
namespace {
constexpr std::int64_t now=1800000000000LL;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
MessagingContext context(){MessagingContext c;c.station.settings={"N0CALL/P","EM73AA",{}, {}};c.station.requestedDialHz=14078000;c.station.offsetHz=1500;c.armed=c.monitoring=c.radioReady=true;return c;}
MessagingSettings settings(){MessagingSettings p;p.weatherReplies=p.autoReply=true;p.watchdogMinutes=0;return p;}
Activity query(std::int64_t when=now,std::string text="WX? EM73AA",std::string from="K1ABC",std::string to="N0CALL/P"){Activity a;a.messageId=when;a.utcMs=a.lastUtcMs=when;a.from=std::move(from);a.to=std::move(to);a.command=" ";a.payload=std::move(text);a.complete=true;return a;}
const std::string forecast="WX EM73AA 2027-01-15 UTC HI 12C LO 2C RAIN 1.5MM WIND 25KM/H FROM 270DEG SRC OPEN-METEO";
QByteArray fixture(){return QJsonDocument(QJsonObject{{"daily",QJsonObject{{"time",QJsonArray{"2027-01-15"}},{"temperature_2m_max",QJsonArray{12}},{"temperature_2m_min",QJsonArray{2}},{"precipitation_sum",QJsonArray{1.5}},{"wind_speed_10m_max",QJsonArray{25}},{"wind_direction_10m_dominant",QJsonArray{270}}}},{"daily_units",QJsonObject{{"temperature_2m_max",QString::fromUtf8("°C")},{"precipitation_sum","mm"},{"wind_speed_10m_max","km/h"}}}}).toJson();}
WeatherReplyRequest start(MessagingService& s,const MessagingContext& c,Activity a=query()){s.receive(a,c,now);auto r=s.takeWeatherRequest(c,now);check(r.has_value(),"eligible weather query not scheduled");return *r;}
void parsing(){
    for(const auto text:{"WX?","WIND? EM73AA 5","wx? em73aa00 0","WX? -30,120 2","WX? 1"})check(parseWeatherQuery(text,"EM73AA").has_value(),"valid weather query rejected");
    for(const auto text:{"WX EM73","WX? EM73AA 6","WIND? EM73AA -1","WX? EM73AA 01","WX? EM73AA 1 EXTRA","WX? ZZ99","WX? http://host","WX? 91,0","MSG WX? EM73AA","HELLO WX? EM73AA","WX??"})check(!parseWeatherQuery(text,"EM73AA"),"malformed weather query accepted");
    check(!parseWeatherQuery("WX?",""),"missing default location fabricated");check(parseWeatherQuery("WX? 1","EM73AA")->day==1,"day-only request wrong");
    check(std::string(ghostNetReferenceUrl)=="https://github.com/N4EAC/JS8call-Pro/blob/main/docs/ghostnet_version_1.5.pdf","GhostNet help points outside Pro repository");check(std::string(weatherHelpText).find("AUTO")!=std::string::npos&&std::string(weatherHelpText).find("WIND?")!=std::string::npos,"weather help missing gates/syntax");
    check(!MessagingSettings{}.weatherReplies,"weather responder enabled by default");
}
void gates(){
    auto c=context();
    for(int stage=0;stage<3;++stage)for(int gate=0;gate<10;++gate){MessagingService s(1);auto prefs=settings();s.configure(prefs,now);auto altered=c;auto bad=prefs;switch(gate){case 0:bad.weatherReplies=false;break;case 1:bad.autoReply=false;break;case 2:altered.armed=false;break;case 3:altered.monitoring=false;break;case 4:altered.radioReady=false;break;case 5:altered.replay=true;break;case 6:altered.busy=true;break;case 7:altered.station.draft="UNSENT";break;case 8:bad.block={"K1ABC"};break;case 9:bad.allow={"W1AW"};break;}
        if(stage==0){s.configure(bad,now);s.receive(query(),altered,now);check(!s.takeWeatherRequest(altered,now),"closed receive gate scheduled a fetch");}
        else{const auto r=start(s,c);if(stage==1){s.configure(bad,now+1);check(!s.completeWeatherRequest(r,forecast,altered,now+1),"closed completion gate queued a reply");}else{check(s.completeWeatherRequest(r,forecast,c,now+1),"valid weather completion failed");s.configure(bad,now+2);check(!s.next(altered,now+2),"closed dispatch gate allowed a weather reply");check(!s.prepare(altered,now+2),"closed gate produced a manual weather draft");}}
    }
    for(int invalid=0;invalid<11;++invalid){MessagingService s(1);auto p=settings();p.groups={"@GROUP"};s.configure(p,now);auto a=query();switch(invalid){case 0:a.complete=false;break;case 1:a.checksumValid=false;break;case 2:a.sequenceValid=false;break;case 3:a.lowConfidence=true;break;case 4:a.missingFrame=true;break;case 5:a.replay=true;break;case 6:a.to="@ALLCALL";break;case 7:a.to="@GROUP";break;case 8:a.to="K2ABC";break;case 9:a.from="N0CALL";break;case 10:a.command=">";break;}s.receive(a,c,now);check(!s.takeWeatherRequest(c,now),"invalid/group/relay/replay query scheduled weather");}
    for(int change=0;change<7;++change){MessagingService s(1);s.configure(settings(),now);auto r=start(s,c);auto changed=c;switch(change){case 0:s.cancel();break;case 1:s.changeDial(14078000,7078000);break;case 2:changed.station.settings.callsign="K2ABC";break;case 3:changed.station.requestedDialHz=7078000;break;case 4:{auto p=settings();p.autoReply=false;s.configure(p,now+1);s.configure(settings(),now+2);break;}case 5:{auto p=settings();p.weatherReplies=false;s.configure(p,now+1);s.configure(settings(),now+2);break;}case 6:changed.armed=false;s.updateContext(changed,now+1);changed=c;break;}check(!s.completeWeatherRequest(r,forecast,changed,now+3),"stale request survived HALT/profile/gate changes");}
    {MessagingService s(1);s.configure(settings(),now);auto r=start(s,c);check(!s.completeWeatherRequest(r,forecast,c,now+120000),"expired query replied");}
    for(const auto bad:std::vector<std::string>{"","WX\nMALFORMED",std::string(513,'X')}){MessagingService s(1);s.configure(settings(),now);const auto r=start(s,c);check(!s.completeWeatherRequest(r,bad,c,now+1)&&s.status().pending.empty(),"failed/invalid forecast produced RF text");}
    {MessagingService s(1);auto p=settings();p.watchdogMinutes=1;s.configure(p,now);s.receive(query(now+60000),c,now+60000);check(!s.takeWeatherRequest(c,now+60000),"idle watchdog allowed weather fetch");}
    {MessagingService s(1);auto p=settings();p.confirmation=true;s.configure(p,now);const auto r=start(s,c);check(s.completeWeatherRequest(r,forecast,c,now+1),"confirmation request not queued");auto pending=s.status().pending;check(pending.size()==1&&!pending[0].approved&&!s.next(c,now+2),"confirmation bypassed");check(s.approve(pending[0].id,true,now+3),"weather approval rejected");auto reply=s.next(c,now+4);check(reply&&reply->requiresAuto&&!reply->manual&&reply->text=="K1ABC "+forecast,"approved weather reply left standard queue path");}
    {MessagingService s(1);auto prefs=settings();prefs.confirmation=true;s.configure(prefs,now);const auto r=start(s,c);check(s.completeWeatherRequest(r,forecast,c,now+1),"approval TTL setup failed");const auto id=s.status().pending[0].id;check(s.approve(id,true,now+89000),"unexpired weather approval rejected");check(s.status().pending[0].expiresMs==now+120000&&!s.next(c,now+120000),"approval extended weather beyond its request lifetime");}
    {MessagingService s(1);s.configure(settings(),now);auto r=start(s,c);s.receive(query(),c,now);check(!s.takeWeatherRequest(c,now),"duplicate request fetched twice");s.completeWeatherRequest(r,{},c,now+1);s.receive(query(now+10000),c,now+10000);check(!s.takeWeatherRequest(c,now+10000),"per-sender rate limit bypassed");s.receive(query(now+30000),c,now+30000);check(s.takeWeatherRequest(c,now+30000).has_value(),"sender cooldown never recovers");}
    {MessagingService s(1);s.configure(settings(),now);for(int i=0;i<5;++i)s.receive(query(now+i*5000,"WX? EM73AA","K"+std::to_string(i+1)+"ABC"),c,now+i*5000);int requests=0;while(s.takeWeatherRequest(c,now+20000))++requests;check(requests==4,"outstanding weather queue unbounded");}
    {MessagingService s(1);s.configure(settings(),now);const auto r=start(s,c);s.completeWeatherRequest(r,forecast,c,now+1);const auto p=s.next(c,now+2);check(p.has_value(),"weather dispatch missing");auto busy=c;busy.busy=true;busy.radioReady=false;check(s.weatherTransmissionValid(p->id,busy,now+3),"normal output-active state canceled weather");check(!s.weatherTransmissionValid(p->id,busy,now+120001)&&s.weatherTransmissionValid(p->id,busy,now+120001,true),"request TTL truncated an already-started message");auto prefs=settings();prefs.weatherReplies=false;s.configure(prefs,now+4);prefs.weatherReplies=true;s.configure(prefs,now+5);check(!s.weatherTransmissionValid(p->id,busy,now+6),"handoff raced opt-out/re-enable before PTT");}
    {MessagingService s(1);s.configure(settings(),now);s.receive(query(),c,now);s.receive(query(now+1000,"WIND? EM73AA","K2ABC"),c,now+1000);check(s.takeWeatherRequest(c,now).has_value()&&!s.takeWeatherRequest(c,now+1000),"global fetch cooldown bypassed");}
}
void wire(){
    auto c=context();for(const auto& mode:modes)for(bool wind:{false,true}){
        c.station.speed=mode.speed;MessagingService s(1);s.configure(settings(),now);MessageEngine decoder;std::int64_t observed=now;
        auto frames=encodeMessage({"K1ABC","FN31",{},{}},std::string("N0CALL ")+(wind?"WIND?":"WX?")+" EM73AA",mode.speed);
        for(const auto& f:frames){JS8::Event::Decoded d{120000,-12,.2f,1500.f,f.packed,f.bits,1.f,int(mode.speed)};if(auto a=decoder.accept(d,now,observed++)){a->dialHz=c.station.requestedDialHz;s.receive(*a,c,now);}}
        auto request=s.takeWeatherRequest(c,now);check(request&&request->query.windOnly==wind,"real JS8 query frames did not schedule weather");
        auto future=std::async(std::launch::async,[q=request->query]{return fetchWeatherReply(q,[](const QUrl& url){check(url.host()=="api.open-meteo.com"&&url.query().contains("timezone=UTC"),"forecast URL changed");std::this_thread::sleep_for(std::chrono::milliseconds(15));return fixture();});});check(s.status().pending.empty(),"reply queued before forecast completed");const auto bulletin=future.get();check(s.completeWeatherRequest(*request,bulletin,c,now+100),"fixture forecast did not queue weather");auto reply=s.next(c,now+101);check(reply&&reply->text.starts_with(wind?"K1ABC WIND EM73AA":"K1ABC WX EM73AA"),"weather reply recipient/type wrong");
        MessageEngine receiver;std::optional<Activity> complete;for(const auto& f:encodeMessage(c.station.settings,reply->text,mode.speed)){JS8::Event::Decoded d{120000,-12,.1f,1500.f,f.packed,f.bits,1.f,int(mode.speed)};if(auto a=receiver.accept(d,now,observed++);a&&a->complete)complete=a;}
        check(complete&&complete->checksumValid&&complete->sequenceValid&&complete->to=="K1ABC"&&complete->from=="N0CALL/P"&&complete->payload.find("SRC OPEN-METEO")!=std::string::npos,"reply wire roundtrip lost recipient, checksum or forecast");
        check(!s.completeWeatherRequest(*request,bulletin,c,now+102),"forecast completion queued twice");
    }
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{const auto part=argc>1?std::string(argv[1]):"all";if(part=="query"||part=="all")parsing();if(part=="gates"||part=="all")gates();if(part=="wire"||part=="all")wire();std::cout<<"Offline weather "<<part<<": PASS (no radio/audio/TX)\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
