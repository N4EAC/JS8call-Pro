// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/StationMap.h"
#include "engine/RadioEngine.h"
#include <QCoreApplication>
#include <iostream>
#include <stdexcept>
using namespace js8pro;
namespace {
void check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
Activity received(std::string call,std::string grid,std::string cmd,std::int64_t stamp){Activity a;a.messageId=stamp;a.from=call;a.grid=grid;a.command=cmd;a.to="@ALLCALL";a.utcMs=a.lastUtcMs=stamp;a.complete=true;return a;}
void recipients(){
    for(const auto& mode:modes){
        const StationSettings own{"N0CALL","EM73",{}, {}};
        struct Case{std::string text,selected,recipient;bool data=false;};
        for(const auto& c:std::vector<Case>{{"@ALLCALL CQ K1ABC","",""},{"CQ CQ CQ EM73 K1ABC","",""},{"HEARTBEAT EM73","",""},{"`FREE TEXT K1ABC","K2ABC",""},{"K1ABC SNR?","","K1ABC"},{"HELLO K1ABC","K2ABC","K2ABC"},{"K1ABC>K2ABC TEST","","K1ABC"},{"N0CALL: K1ABC SNR?","","K1ABC"},{"K1ABC/P SNR?","","K1ABC/P"},{"@GROUP MSG K1ABC","","@GROUP"},{"FREE K1ABC","K2ABC","",true}}){
            std::string recipient="stale";const auto actual=encodeMessage(own,c.text,mode.speed,c.selected,true,c.data,&recipient);const auto reference=encodeMessage(own,c.text,mode.speed,c.selected,true,c.data);check(recipient==c.recipient,"encoded recipient does not match actual directed header");check(actual.size()==reference.size(),"requesting recipient metadata changed frame count");for(unsigned i=0;i<actual.size();++i)check(actual[i].packed==reference[i].packed&&actual[i].bits==reference[i].bits&&actual[i].tones==reference[i].tones,"recipient metadata changed wire encoding");
        }
    }
    StationMap map;map.identity("N0CALL","EM73");TransmitEvent e;e.utcMs=20000;e.text="@ALLCALL CQ K1ABC";e.displayText="N0CALL: @ALLCALL CQ K1ABC";e.state="Transmitting";map.transmitted(e);check(map.stations.empty(),"a mentioned callsign became a contact");e.recipient="K2ABC";e.state="Queued";map.transmitted(e);check(map.stations.empty(),"queued message created contact");e.state="Transmitting";e.displayText.clear();map.transmitted(e);check(map.stations.empty(),"message without started frame created contact");e.displayText="N0CALL: K2ABC HELLO K1ABC";map.transmitted(e);check(map.stations.size()==1&&map.stations.at("K2ABC").contact,"actual next-hop recipient missing");e.state="Cancelled";e.recipient="K3ABC";map.transmitted(e);check(!map.stations.contains("K3ABC"),"cancelled message created a contact");
}
std::string call(int i){return "K"+std::to_string(i%10)+"A"+char('A'+(i/10)%26)+char('A'+(i/260)%26);}
void capacityIdentity(){
    StationMap map;map.identity("N0CALL","EM73");for(int i=0;i<1200;++i)map.contacted(call(i),10000+i);check(map.stations.size()==1000&&!map.stations.contains(call(0))&&map.stations.contains(call(1199)),"outgoing contacts bypassed station bound or evicted newest");map.clear();map.receive(received("K1ABC","FN31"," CQ",20000),20000);map.contacted("K1ABC",21000);map.contacted("K2ABC",22000);map.identity("N0CALL/P","EM74");check(map.stations.at("K1ABC").contact,"portable suffix/grid edit erased same operator contacts");map.manual=true;map.identity("K1ABC","EM74");check(!map.stations.contains("K1ABC")&&!map.stations.at("K2ABC").contact&&!map.focus&&map.manual,"new operator inherited contacts or plotted self; manual view changed");map.contacted("K2ABC",24000);map.identity("","EM74");check(!map.stations.at("K2ABC").contact,"clearing own callsign retained contact links");
}
void ordering(){
    StationMap map;map.identity("N0CALL","EM73");auto newer=received("K1ABC","FN31"," CQ",20000);map.receive(newer,30000);const auto deadline=map.focusUntil;auto older=received("K1ABC","QF56"," HEARTBEAT",10000);map.receive(older,31000);check(map.stations.at("K1ABC").cq&&!map.stations.at("K1ABC").heartbeat&&map.stations.at("K1ABC").grid=="FN31"&&map.stations.at("K1ABC").seen==20000&&map.focusUntil==deadline,"late decode overwrote newer state or restarted zoom");
    auto partial=received("K2ABC","FN32"," MSG",21000);partial.to="N0CALL";partial.complete=false;map.receive(partial,32000);check(!map.stations.at("K2ABC").contact,"unverified partial payload established contact");partial.complete=true;partial.checksumValid=false;map.receive(partial,33000);check(!map.stations.at("K2ABC").contact,"invalid checksum established contact");partial.checksumValid=true;map.receive(partial,34000);check(map.stations.at("K2ABC").contact,"verified complete message did not establish contact");
    auto unknown=received("K3ABC",""," SNR",25000);map.receive(unknown,35000);auto grid=received("K3ABC","IO91"," HEARTBEAT",15000);map.receive(grid,36000);check(map.stations.at("K3ABC").located&&map.stations.at("K3ABC").seen==25000&&!map.stations.at("K3ABC").heartbeat,"older decode could not fill missing grid without regressing newer status");
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{if(argc!=2)return 2;const std::string name=argv[1];if(name=="recipient")recipients();else if(name=="capacity-identity")capacityIdentity();else if(name=="ordering")ordering();else return 2;std::cout<<"Map defects "<<name<<": PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
