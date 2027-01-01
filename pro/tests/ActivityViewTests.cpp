// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ActivityView.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace js8pro;
namespace {
constexpr std::int64_t now=1800000000000LL;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Activity row(std::string call,int offset,std::int64_t age=0){Activity a;a.from=call;a.text=call+": TEST";a.offsetHz=offset;a.utcMs=a.lastUtcMs=now-age;return a;}
std::string order(const std::vector<Activity>& rows){std::string out;for(const auto& a:rows)out+=a.from+",";return out;}
void aging(){
    // Oracle uses the unchanged upstream whole-second Qt expression.
    for(int minutes:{0,1,2,60,1440})for(std::int64_t age:{-1000LL,0LL,59999LL,60000LL,119999LL,120000LL,3600000LL,86400000LL}){
        auto a=row("K1ABC",1000,age);const bool original=!minutes||QDateTime::fromMSecsSinceEpoch(a.lastUtcMs,QTimeZone::utc()).secsTo(QDateTime::fromMSecsSinceEpoch(now,QTimeZone::utc()))/60<minutes;
        check(activityFresh(a,minutes,now)==original,"whole-minute aging differs from upstream");check(bandActivityVisible(a,minutes,1000,true,now),"selected band row aged out");check(bandActivityVisible(a,minutes,{},true,now)==original,"unselected band aging mismatch");
    }
    auto a=row("K1ABC",1000,120000);ActivityInbox inbox;check(!callActivityVisible(a,2,"",inbox,now),"inactive call did not expire");check(callActivityVisible(a,2,"K1ABC",inbox,now),"selected call expired");inbox.counts[a.from]=1;check(callActivityVisible(a,2,"",inbox,now),"unread sender expired");
    const std::vector<std::pair<std::int64_t,std::string>> ages{{0,"now"},{14999,"now"},{15000,"15s"},{29999,"15s"},{45000,"45s"},{60000,"1m"},{3600000,"1h"},{86400000,"1d"}};
    for(const auto& [age,expected]:ages)check(activityAge(now-age,now)==expected,"activity age display differs from upstream since()");
    a.lastUtcMs=0;a.utcMs=now-1000;check(activityFresh(a,1,now),"legacy activity timestamp fallback lost");
    a.text="K1ABC: @HB HEARTBEAT EM73";a.command=" HEARTBEAT";a.to="@HB";check(!bandActivityVisible(a,0,1000,false,now),"selection bypassed heartbeat visibility");a.text="";check(!bandActivityVisible(a,0,1000,true,now),"empty band row displayed");
    check(MessagingSettings{}.callsignAgingMinutes==0&&MessagingSettings{}.activityAgingMinutes==2,"new-profile aging defaults differ from original Configuration.cpp");
}
void inboxFlags(){
    InboxItem m;m.type="UNREAD";m.from="K1ABC";m.to="N0CALL";m.utcMs=now-3600000;m.offsetHz=1700;m.grid="FN31";m.snr=-7;
    auto newer=m;newer.utcMs+=1000;newer.snr=-2;auto other=m;other.from="K2ABC";other.to="K3ABC";auto read=m;read.type="READ";auto group=m;group.type="STORE";group.to="@TEST";auto old=group;old.utcMs=now-172800000LL;
    auto state=activityInbox({m,newer,other,read,group,old},"N0CALL/P",now);check(state.counts["K1ABC"]==2&&state.counts["@TEST"]==1&&!state.has("K2ABC"),"inbox ownership/type/48-hour rules differ");check(state.recovered.size()==1&&state.recovered.at("K1ABC").snr==-2&&state.recovered.at("K1ABC").offsetHz==1700,"inbox-only sender metadata not recovered");check(state.nextExpiryMs==group.utcMs+172800000LL,"group expiry cache deadline wrong");auto afterRead=activityInbox({},"N0CALL/P",now,&state);check(!afterRead.has("K1ABC")&&afterRead.recovered.contains("K1ABC")&&callActivityVisible(afterRead.recovered.at("K1ABC"),0,"",afterRead,now)&&!callActivityVisible(afterRead.recovered.at("K1ABC"),2,"",afterRead,now),"mark-read discarded known sender history or bypassed aging");check(!activityInbox({group},"N0CALL/P",group.utcMs+172800000LL).has("@TEST"),"group count survived exact 48-hour boundary");
    auto a=row("K1ABC",1500);a.cqUtc=now-299999;check(callActivityFlag(a,false,now)=="☎","recent CQ icon missing");a.cqUtc=now-300000;check(callActivityFlag(a,false,now).empty(),"CQ flag persisted beyond five minutes");a.ackUtc=now-86400000;check(callActivityFlag(a,false,now)=="★","ACK star incorrectly expired");check(callActivityFlag(a,true,now)=="⚑","unread flag did not override ACK/CQ");
}
void telemetry(){
    for(const auto& [snr,text]:std::vector<std::pair<int,std::string>>{{-61,""},{-60,"-60 dB"},{-9,"-09 dB"},{-1,"-01 dB"},{0,"+00 dB"},{1,"+01 dB"},{9,"+09 dB"},{60,"+60 dB"},{61,""},{-64,""},{std::numeric_limits<int>::max(),""},{std::numeric_limits<int>::min(),""}})check(activitySignalText(snr)==text,"activity SNR padding/range differs from Varicode::formatSNR");
    for(const auto& [seconds,text]:std::vector<std::pair<float,std::string>>{{0,"0 ms"},{.009f,"9 ms"},{-.009f,"-9 ms"},{.0129f,"12 ms"},{-.0129f,"-12 ms"},{.0009f,"0 ms"},{-.0009f,"0 ms"},{1.234f,"1234 ms"}})check(activityDriftText(seconds)==text,"activity drift lost millisecond resolution or truncation differs");
    for(float invalid:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::max()})check(activityDriftText(invalid).empty(),"nonfinite/out-of-range drift displayed as fabricated telemetry");
    auto a=row("K1ABC",1500);a.utcMs=1700000000000LL;a.lastUtcMs=1700000001000LL;check(activityUtcTip(a)=="2023-11-14 22:13:21 UTC","timestamp tooltip not UTC/latest frame");a.lastUtcMs=0;check(activityUtcTip(a)=="2023-11-14 22:13:20 UTC","timestamp fallback lost");a.utcMs=0;check(activityUtcTip(a).empty(),"manual timestamp fabricated");
    a.cqUtc=now-299999;check(callActivityFlagTip(a,false,now)=="Calling CQ (4m)","CQ tooltip age differs");a.cqUtc=now-300000;check(callActivityFlagTip(a,false,now).empty(),"expired CQ tooltip persists");a.ackUtc=now-86400000;check(callActivityFlagTip(a,false,now)=="Hearing Your Station (1d)","ACK tooltip expired or wrong age");check(callActivityFlagTip(a,true,now)=="Message Available","inbox tooltip priority differs");
}
void sortingHighlights(){
    ActivityInbox inbox;std::vector<Activity> rows{row("K3ABC",2000,20000),row("K1ABC",1000,0),row("K2ABC",1000,10000)};
    sortActivityRows(rows,1,false,true,inbox,"EM73");check(order(rows)=="K3ABC,K2ABC,K1ABC,","timestamp not oldest first");sortActivityRows(rows,4,true,true,inbox,"EM73");check(order(rows)=="K3ABC,K2ABC,K1ABC,","offset reverse/tie ordering differs");
    rows[0].ackUtc=now-1;rows[1].ackUtc=now;rows[2].ackUtc=0;sortActivityRows(rows,7,false,true,inbox,"EM73");check(rows[0].from=="K2ABC"&&rows.back().from=="K1ABC","ACK timestamp sort differs");
    rows={row("K1ABC",1000),row("K2ABC",2000),row("K3ABC",3000),row("K4ABC",4000)};rows[0].speed=Speed::Turbo;rows[1].speed=Speed::Normal;rows[2].speed=Speed::Slow;rows[3].speed=Speed::Fast;sortActivityRows(rows,3,false,false,inbox,"EM73");check(order(rows)=="K3ABC,K2ABC,K4ABC,K1ABC,","upstream Slow/Normal/Fast/Turbo order changed");
    for(unsigned i=0;i<rows.size();++i)rows[i].snr=std::vector<int>{-99,-12,12,99}[i];sortActivityRows(rows,2,false,true,inbox,"EM73");check(rows.front().snr==99&&rows.back().snr==-99,"source out-of-range SNR transform differs");
    rows={row("K1ABC",1000),row("K2ABC",2000),row("K3ABC",3000)};rows[0].grid="ZZ99";rows[1].grid="EM74";rows[2].grid="QF56";
    for(int by:{5,6})for(bool reverse:{false,true}){sortActivityRows(rows,by,reverse,true,inbox,"EM73");check(rows.back().from=="K1ABC","invalid grid not sorted last");}
    inbox.counts["K1ABC"]=1;sortActivityRows(rows,5,false,true,inbox,"EM73");check(rows.front().from=="K1ABC","unread sender not pinned above sorted calls");
    UiPreferences prefs;for(int by=0;by<8;++by)for(bool reverse:{false,true}){auto p=prefs;p.bandSort=p.callSort=by;p.bandReverse=p.callReverse=reverse;migrateActivitySort(p,1);check(p.callReverse==(by>=1&&by<=3?!reverse:reverse),"old saved sort direction not migrated");const auto saved=p;migrateActivitySort(p,2);check(p.callReverse==saved.callReverse&&p.bandReverse==saved.bandReverse,"sort migration applied twice");}
    auto a=row("K1ABC",1000);prefs.primaryWords="RED";prefs.secondaryWords="ALERT";a.text="K1ABC: N0CALL CQ ALERT RED";check(activityHighlight(a,prefs,"N0CALL/P")==3,"primary word priority lost");a.text="K1ABC: N0CALL CQ ALERT";check(activityHighlight(a,prefs,"N0CALL/P")==4,"secondary priority lost");a.text="K1ABC: N0CALL CQ";check(activityHighlight(a,prefs,"N0CALL/P")==1,"CQ priority lost");a.text="K1ABC: N0CALL SNR -12";check(activityHighlight(a,prefs,"N0CALL/P")==2,"base callsign not highlighted");a.text="K1ABC: N0CALLX REDWOOD";check(!activityHighlight(a,prefs,"N0CALL/P"),"substring caused false callsign/keyword highlight");
    a.text="PARTIAL TEXT  ";a.lowConfidence=true;a.complete=true;check(bandActivityText(a,"EOT","MFI")=="[PARTIAL TEXT] EOT","low-confidence brackets/EOT not source-compatible");a.sequenceValid=false;check(bandActivityText(a,"EOT","MFI")=="[PARTIAL TEXT] MFI","missing-frame indicator lost");
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{const std::string part=argc>1?argv[1]:"all";if(part=="aging"||part=="all")aging();if(part=="inbox"||part=="all")inboxFlags();if(part=="telemetry"||part=="all")telemetry();if(part=="sorting"||part=="all")sortingHighlights();std::cout<<"Activity "<<part<<": PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
