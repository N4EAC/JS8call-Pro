// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/DynamicStation.h"
#include "messaging/Messaging.h"
#include <QCoreApplication>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace js8pro;
namespace {
void require(bool ok,const char* text){if(!ok){std::cerr<<text<<'\n';std::exit(1);}}
MessagingContext context(){MessagingContext c;c.station.settings={"N0CALL","EM73AA","DIPOLE","READY"};c.armed=c.monitoring=c.radioReady=true;return c;}
void dynamicSettings(){
    const StationSettings saved{"N0CALL","EM73AA","SAVED INFO","SAVED STATUS"};
    DynamicStation d;d.grid="FN31PR";d.info="TEMP INFO";d.status="TEMP STATUS";
    require(d.effective(saved,false)==saved,"Disabled overrides leaked into active station");
    const auto active=d.effective(saved,true);require(active.grid=="FN31PR"&&active.info=="TEMP INFO"&&active.status=="TEMP STATUS","Runtime overrides not applied independently");
    require(saved.grid=="EM73AA"&&saved.info=="SAVED INFO","Configured baseline mutated");
    d.grid="";require(d.effective(saved,true).grid=="EM73AA"&&d.effective(saved,true).info=="TEMP INFO","Empty dynamic grid erased saved grid or another override");
    d.grid="FN";require(d.effective(saved,true).grid=="EM73AA","Short dynamic grid suppressed configured fallback");
    d.info="";require(d.effective(saved,true).info=="SAVED INFO"&&d.effective(saved,true).status=="TEMP STATUS","Clearing INFO lost fallback or STATUS override");
    d.grid="FN31PR";d.enabling(false,true);require(d.grid.empty()&&d.info.empty()&&d.status=="TEMP STATUS","Enabling dynamic info must clear stale location only");
    d.grid="FN31PR";d.enabling(true,true);require(d.grid=="FN31PR","Saving settings while enabled erased live location");
    auto edited=saved;edited.info="EDITED INFO";edited.grid="EM74";
    require(d.effective(edited,true).info=="EDITED INFO"&&d.effective(edited,true).grid=="FN31PR","Edited saved baseline did not coexist with independent runtime overrides");
    d.status.clear();require(d.effective(edited,true).status=="SAVED STATUS","Cleared STATUS erased configured fallback");
}
void cqMacros(){
    auto c=context();MessagingService service(71);MessagingSettings prefs;prefs.cqText="  CQCQCQ <MYGRID4>  ";service.configure(prefs,1700000000000LL);
    require(service.expand("<MYCQ>",c,1700000000000LL)=="CQ CQ CQ EM73","MYCQ did not normalize legacy text before expanding grid");
    prefs.cqText="CQCQCQ <MYINFO>";service.configure(prefs,1700000000000LL);
    require(service.expand("<MYCQ>",c,1700000000000LL)=="CQ CQ CQ DIPOLE","Nested CQ macro expansion failed");
    prefs.cqText=" \t\n ";service.configure(prefs,1700000000000LL);
    require(service.expand("X<MYCQ>Y",c,1700000000000LL)=="XY","Empty MYCQ incorrectly invented a fallback call");
    require(cqMessageTemplate(prefs.cqText)=="CQ CQ CQ <MYGRID4>","On-demand CQ lost its upstream blank-template fallback");
    require(cqMessageTemplate(" CQCQCQ CQCQCQ ")=="CQ CQ CQ CQ CQ CQ","Legacy CQ normalization skipped repeated instances");
}
void transmittedLog(){
    const auto dir=std::filesystem::temp_directory_path()/("pro-transmit-log-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        MessagingService service(72);service.open(dir.string());MessagingSettings prefs;prefs.writeLogs=true;prefs.autoReply=true;prefs.watchdogMinutes=0;service.configure(prefs,1700000000000LL);auto c=context();
        const auto read=[&]{std::ifstream in(dir/"ALL.TXT");return std::string(std::istreambuf_iterator<char>(in),{});};
        service.finished(1,"K1ABC HELLO UNSENT SUFFIX",c,1700000001000LL,false,true,"N0CALL: K1ABC HELLO ");
        auto log=read();require(log.find("N0CALL: K1ABC HELLO")!=std::string::npos&&log.find("UNSENT")==std::string::npos,"Interrupted TX log claims an unsent suffix");
        Activity agn;agn.messageId=2;agn.utcMs=agn.lastUtcMs=1700000002000LL;agn.from="K1ABC";agn.to="N0CALL";agn.command=" AGN?";agn.complete=true;
        service.receive(agn,c,agn.utcMs);auto reply=service.next(c,agn.utcMs);require(reply&&reply->text=="N0CALL: K1ABC HELLO","AGN history differs from actual transmitted prefix");
        log=read(); // The received AGN request has its own legitimate RX log entry.
        service.finished(3,"NEVER STARTED",c,1700000003000LL,false,false,{});require(read()==log,"Pre-key cancellation wrote a TX log");
        service.finished(4,"UNKNOWN PREFIX UNSENT",c,1700000004000LL,false,true,{});require(read()==log,"Interrupted transmission without decoded prefix logged original unsent text");
        service.finished(5,"K1ABC COMPLETE",c,1700000005000LL,true,true,{});log=read();require(log.find("K1ABC COMPLETE")!=std::string::npos,"Completed transmission without display text lost its log");
        service.finished(6,"ORIGINAL DRAFT",c,1700000006000LL,true,true,"N0CALL: K1ABC ACTUAL TEXT");log=read();require(log.find("ACTUAL TEXT")!=std::string::npos&&log.find("ORIGINAL DRAFT")==std::string::npos,"Complete TX log ignored actual transmitted text");
    }
    std::filesystem::remove_all(dir);
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);require(argc==2,"Specify parity case");const std::string which=argv[1];
    if(which=="dynamic-settings")dynamicSettings();else if(which=="cq-macros")cqMacros();else if(which=="transmitted-log")transmittedLog();else require(false,"Unknown parity case");
    std::cout<<which<<": PASS\n";
}
