// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Messaging.h"
#include <filesystem>
#include <chrono>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <cstdio>
#include <atomic>
#include <thread>
using namespace js8pro;
namespace {
void require(bool ok,const char* text){if(!ok){std::cerr<<text<<'\n';std::exit(1);}}
constexpr std::int64_t epoch=1700000000000LL;
MessagingContext context(){MessagingContext c;c.station.settings={"N0CALL","EM73AA","DIPOLE <MYGRID4>","READY"};c.station.requestedDialHz=14078000;c.armed=c.monitoring=c.radioReady=true;return c;}
Activity incoming(const std::string& command,const std::string& body="",std::int64_t time=epoch,const std::string& from="K1ABC",const std::string& to="N0CALL"){
    Activity a;a.messageId=static_cast<std::uint64_t>(time);a.utcMs=a.lastUtcMs=time;a.from=from;a.to=to;a.command=command;a.payload=body;a.text=from+": "+to+command+" "+body;a.complete=true;a.snr=-12;return a;
}
MessagingSettings automatic(){MessagingSettings p;p.autoReply=true;p.watchdogMinutes=0;return p;}
std::string contents(const std::filesystem::path& path){std::ifstream file(path);return {std::istreambuf_iterator<char>(file),{}};}
}
int main(){
    {MessageStore store;const auto initial=store.inboxRevision();store.state("test","unrelated");require(store.inboxRevision()==initial,"Unrelated settings trigger inbox refresh");InboxItem item;item.type="STORE";item.to="@GROUP";item.text="LIVE REFRESH";const auto id=store.put(item,"unique");const auto inserted=store.inboxRevision();require(inserted>initial,"Inbox arrival revision not published");require(store.put(item,"unique")==id&&store.inboxRevision()==inserted,"Deduplicated inbox arrival triggers redundant refresh");store.delivered(id,"K1ABC");const auto delivered=store.inboxRevision();require(delivered>inserted,"Group delivery does not refresh inbox");store.setType(id,"READ");const auto read=store.inboxRevision();require(read>delivered,"Read-state change does not refresh inbox");store.erase(id);require(store.inboxRevision()>read,"Message deletion does not refresh inbox");}

    const auto path=std::filesystem::temp_directory_path()/("js8pro-message-tests-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        MessageStore store(path.string());InboxItem item;item.from="K1ABC";item.to="N0CALL";item.text="HELLO FROM RADIO";item.utcMs=epoch;item.dialHz=14078000;
        const auto id=store.put(item,"unique-reception");require(id>0&&store.put(item,"unique-reception")==id&&store.unreadCount()==1,"Inbox duplicate suppression failed");
        store.setType(id,"READ");require(store.unreadCount()==0,"Inbox read state failed");
        const auto saved=store.save({0,"QSO","HELLO <CALL> <MYGRID4>"});store.save({saved,"Updated","73 <MYCALL>"});require(store.saved().size()==1&&store.saved()[0].text=="73 <MYCALL>","Saved-message update failed");
        QsoEntry qso;qso.call="K1ABC";qso.grid="FN31";qso.onMs=epoch;qso.offMs=epoch+60000;qso.frequencyHz=14079500;qso.sent="-12";qso.received="+03";qso.stationCall="N0CALL";qso.stationGrid="EM73AA";qso.comments="A, B and \"C\"";
        require(store.logQso(qso)>0,"QSO storage failed");
        const auto adif=contents(path/"js8call_log.adi");require(adif.find("<mode:4>MFSK")!=std::string::npos&&adif.find("<submode:3>JS8")!=std::string::npos&&adif.find("<freq:9>14.079500")!=std::string::npos&&adif.find("<eor>")!=std::string::npos,"ADIF fields or RF frequency changed");
        require(contents(path/"js8call.log").find("\"A, B and \"\"C\"\"\"")!=std::string::npos,"Text log did not escape CSV data");
        require(parseUtc(utcText(epoch))==epoch,"UTC timestamps changed with the host timezone");
    }
    {
        MessageStore store(path.string());require(store.inbox().size()==1&&store.inbox()[0].type=="READ"&&store.saved().size()==1&&store.qsos().size()==1,"Message/saved/log persistence failed after restart");
        store.eraseSaved(store.saved()[0].id);require(store.saved().empty(),"Saved message deletion failed");
    }
    auto c=context();
    {
        MessagingService service(10);auto prefs=automatic();prefs.autoReply=false;service.configure(prefs,epoch);
        service.receive(incoming(" SNR?"),c,epoch);require(!service.next(c,epoch),"AUTO-off query keyed TX");
        const auto prepared=service.prepare(c,epoch);require(prepared&&prepared->text=="K1ABC SNR -12","AUTO-off query was not prepared for review");service.abandon(prepared->id);
        prefs.autoReply=true;service.configure(prefs,epoch+15000);
        auto broken=incoming(" MSG","MISSING FRAME",epoch+15000);broken.sequenceValid=false;service.receive(broken,c,epoch+15000);require(service.store()->inbox().empty()&&!service.next(c,epoch+15000),"Broken sequence caused inbox/ACK side effects");
        service.receive(incoming(" MSG","HELLO *DE* W9XYZ",epoch+30000,"K2ZZZ"),c,epoch+30000);auto reply=service.next(c,epoch+30000);require(reply&&reply->text=="K2ZZZ>W9XYZ ACK","Received MSG did not ACK its reverse relay path");service.finished(reply->id,reply->text,c,epoch+30000,true,true);
        service.receive(incoming(" HEARING","W8IND",epoch+45000,"K3ABC"),c,epoch+45000);
        service.receive(incoming(" QUERY CALL","W8IND?",epoch+60000),c,epoch+60000);require(!service.next(c,epoch+60000),"Indirect HEARING data became a directly-heard report");
        service.receive(incoming(" SNR","+03",epoch+75000,"W9XYZ"),c,epoch+75000);
        service.receive(incoming(">","QUERY CALL W9XYZ? *DE* K4ABC",epoch+90000,"K2ZZZ"),c,epoch+90000);reply=service.next(c,epoch+90000);require(reply&&reply->text=="K2ZZZ>K4ABC YES -12 (15S)","Relayed QUERY CALL lost its callsign/path/upstream age format");service.finished(reply->id,reply->text,c,epoch+90000,true,true);
    }
    {
        MessagingService service(11);auto prefs=automatic();prefs.heartbeatNetworking=prefs.heartbeats=prefs.heartbeatAcks=true;service.configure(prefs,epoch);
        auto peer=incoming(" HEARTBEAT","FN31",epoch,"K1ABC","@HB");peer.offsetHz=750;auto tuned=c;tuned.station.offsetHz=750;service.receive(peer,tuned,epoch);const auto reply=service.next(tuned,epoch);require(reply&&std::abs(reply->offsetHz-750)>=mode(c.station.speed).bandwidthHz+10,"Heartbeat ACK reused an occupied receive offset");
    }
    {
        MessagingService service(1);auto prefs=automatic();prefs.autoReply=false;service.configure(prefs,epoch);
        service.receive(incoming(" SNR?"),c,epoch);require(!service.next(c,epoch),"AUTO-off station replied");
        prefs.autoReply=true;service.configure(prefs,epoch);service.receive(incoming(" SNR?","",epoch+15000),c,epoch+15000);
        auto p=service.next(c,epoch+15000);require(p&&p->text=="K1ABC SNR -12","SNR auto reply did not match upstream syntax");service.finished(p->id,p->text,c,epoch+15000,true,true);
        service.receive(incoming(" INFO?","",epoch+30000),c,epoch+30000);p=service.next(c,epoch+30000);require(p&&p->text=="K1ABC INFO DIPOLE EM73","INFO macro reply failed");service.finished(p->id,p->text,c,epoch+30000,true,true);
        service.receive(incoming(" AGN?","",epoch+45000),c,epoch+45000);p=service.next(c,epoch+45000);require(p&&p->text=="K1ABC INFO DIPOLE EM73","AGN did not repeat the last completed TX");service.finished(p->id,p->text,c,epoch+45000,true,true);
        auto replay=incoming(" MSG","RECORDED MESSAGE",epoch+60000);replay.replay=true;service.receive(replay,c,epoch+60000);require(service.store()->inbox().empty()&&!service.next(c,epoch+60000),"Recorded audio caused inbox/automatic-TX side effects");
    }
    {
        MessagingService service(2);auto p=automatic();p.autoReply=false;service.configure(p,epoch);
        const auto msg=incoming(" MSG","HELLO");service.receive(msg,c,epoch);service.receive(msg,c,epoch);require(service.store()->unreadCount()==1&&!service.next(c,epoch),"Inbox did not receive exactly once while AUTO was off");
        p.autoReply=true;p.confirmation=true;service.configure(p,epoch+15000);service.receive(incoming(" MSG","SECOND",epoch+15000),c,epoch+15000);
        require(!service.next(c,epoch+15000)&&service.status().pending.size()==1,"Unapproved automatic reply transmitted");const auto id=service.status().pending.front().id;service.approve(id,true,epoch+15000);const auto reply=service.next(c,epoch+15000);require(reply&&reply->text=="K1ABC ACK","Incoming MSG ACK syntax failed");service.finished(reply->id,reply->text,c,epoch+15000,true,true);
        auto bad=incoming(" MSG","BAD CRC",epoch+30000);bad.checksumValid=false;service.receive(bad,c,epoch+30000);require(service.store()->unreadCount()==2,"Invalid CRC was stored");
    }
    {
        MessagingService service(17);service.configure(automatic(),epoch);
        service.finished(0,"FULL UNSENT SUFFIX",c,epoch,false,true,"N0CALL: K1ABC PARTIAL ");
        service.receive(incoming(" AGN?","",epoch+15000),c,epoch+15000);auto repeat=service.next(c,epoch+15000);
        require(repeat&&repeat->text=="N0CALL: K1ABC PARTIAL","AGN repeated unsent text or lost the halted transmitted prefix");
        service.finished(repeat->id,repeat->text,c,epoch+15000,true,true,repeat->text);
        service.finished(0,"NEVER STARTED",c,epoch+30000,false,false);
        service.receive(incoming(" AGN?","",epoch+45000),c,epoch+45000);repeat=service.next(c,epoch+45000);
        require(repeat&&repeat->text=="N0CALL: K1ABC PARTIAL","A cancelled queued draft replaced the previous transmission");
        service.finished(repeat->id,repeat->text,c,epoch+45000,true,true,repeat->text);
        auto group=incoming(" AGN?","",epoch+60000,"K1ABC","@ALLCALL");service.receive(group,c,epoch+60000);require(!service.next(c,epoch+60000),"ALLCALL AGN created a repeat loop");
    }
    {
        MessagingService service(21);auto prefs=automatic();setGroupSubscription(prefs," @test ",true);setGroupSubscription(prefs,"@TEST",true);
        require(prefs.groups==std::vector<std::string>{"@TEST"},"Adding a group did not normalize/deduplicate membership");
        service.configure(prefs,epoch);service.receive(incoming(" SNR?","",epoch,"K1ABC","@TEST"),c,epoch);auto reply=service.next(c,epoch);
        require(reply&&reply->text=="K1ABC SNR -12","Joined group did not participate in directed replies");service.finished(reply->id,reply->text,c,epoch,true,true);
        service.receive(incoming(" MSG","TEAM MESSAGE",epoch+1000,"K1ABC","@TEST"),c,epoch+1000);reply=service.next(c,epoch+1000);require(service.store()->unreadCount()==1&&reply&&reply->text=="K1ABC ACK","Joined group did not receive/acknowledge a stored message");service.finished(reply->id,reply->text,c,epoch+1000,true,true);
        setGroupSubscription(prefs,"@TEST",false);service.configure(prefs,epoch+15000);service.receive(incoming(" SNR?","",epoch+15000,"K1ABC","@TEST"),c,epoch+15000);require(!service.next(c,epoch+15000),"Removed group still caused automatic replies");service.receive(incoming(" MSG","NOT SUBSCRIBED",epoch+16000,"K1ABC","@TEST"),c,epoch+16000);require(service.store()->unreadCount()==1,"Removed group still accepted new group messages");
        setGroupSubscription(prefs,"@ALLCALL",false);require(prefs.avoidAllcall&&subscribedGroups(prefs).empty(),"Removing ALLCALL did not update participation");
        setGroupSubscription(prefs,"@ALLCALL",true);require(!prefs.avoidAllcall&&subscribedGroups(prefs)==std::vector<std::string>{"@ALLCALL"},"Rejoining ALLCALL did not restore participation");
        bool rejected=false;try{setGroupSubscription(prefs,"@TOO-LONG",true);}catch(...){rejected=true;}require(rejected,"Invalid group subscription accepted");
    }
    {
        MessagingService service(22);service.configure(automatic(),epoch);auto heard=incoming(" CQ","",epoch,"K1ABC","@ALLCALL");heard.offsetHz=1500;service.receive(heard,c,epoch);
        service.changeDial(14078000,7078000);require(service.heard().empty(),"Heard station crossed into another band");auto forty=c;forty.station.requestedDialHz=7078000;service.receive(incoming(" CQ","",epoch+15000,"K2ZZZ","@ALLCALL"),forty,epoch+15000);
        service.changeDial(7078000,14079000);require(service.heard().size()==1&&service.heard().front().from=="K1ABC"&&service.heard().front().offsetHz==500&&service.heard().front().dialHz==14079000,"Returning to a band lost its heard history or retimed offsets incorrectly");
        auto twenty=c;twenty.station.requestedDialHz=14079000;service.receive(incoming(" QUERY CALL","K1ABC?",epoch+30000,"K3ABC"),twenty,epoch+30000);auto reply=service.next(twenty,epoch+30000);require(reply&&reply->text=="K3ABC YES -12 (30S)","Restored band history was absent from QUERY CALL");service.finished(reply->id,reply->text,twenty,epoch+30000,true,true);
        service.clearHeard("K1ABC");service.receive(incoming(" QUERY CALL","K1ABC?",epoch+45000,"K3ABC"),twenty,epoch+45000);require(!service.next(twenty,epoch+45000),"Removed station remained in QUERY CALL replies");
        service.clearHeard();service.receive(incoming(" HEARING?","",epoch+60000,"K3ABC"),twenty,epoch+60000);reply=service.next(twenty,epoch+60000);require(reply&&reply->text=="K3ABC HEARING","Cleared call history remained in HEARING replies");service.finished(reply->id,reply->text,twenty,epoch+60000,true,true);
        service.clearHeard({},true);service.changeDial(14079000,7078000);require(service.heard().empty(),"Clear All left a cached band history behind");
    }
    {
        MessagingService service(12);auto p=automatic();p.confirmation=true;p.watchdogMinutes=0;service.configure(p,epoch);
        service.receive(incoming(" SNR?"),c,epoch);auto pending=service.status().pending.front();
        require(pending.approvalDeadlineMs==epoch+90000,"Automatic confirmation deadline differs from upstream 90 seconds");
        require(!service.next(c,epoch+89999),"Unapproved reply transmitted before deadline");
        service.approve(pending.id,true,epoch+90000);require(service.status().pending.empty(),"Expired confirmation was accepted");
        service.receive(incoming(" SNR?","",epoch+120000),c,epoch+120000);pending=service.status().pending.front();
        service.approve(pending.id,true,epoch+209999);const auto reply=service.next(c,epoch+240000);
        require(reply&&reply->id==pending.id,"Late approval did not refresh delivery lifetime");service.finished(reply->id,reply->text,c,epoch+240000,true,true);
        require(!service.next(c,epoch+240001),"Approved automatic reply was transmitted twice");
        service.receive(incoming(" SNR?","",epoch+300000),c,epoch+300000);service.next(c,epoch+390000);
        require(service.status().pending.empty(),"Unanswered confirmation remained queued after timeout");
    }
    {
        MessagingService service(3);auto p=automatic();p.allow={"W9XYZ"};service.configure(p,epoch);service.receive(incoming(" SNR?"),c,epoch);require(!service.next(c,epoch),"Whitelist was ignored");
        p.allow.clear();p.block={"K1ABC"};service.configure(p,epoch+15000);service.receive(incoming(" SNR?","",epoch+15000,"K1ABC/P"),c,epoch+15000);require(!service.next(c,epoch+15000),"Base-callsign blacklist was ignored");
        p.block.clear();service.configure(p,epoch+30000);auto bad=incoming(" SNR?","",epoch+30000);bad.lowConfidence=true;service.receive(bad,c,epoch+30000);require(!service.next(c,epoch+30000),"Low confidence decode caused automatic TX");
        service.receive(incoming(" SNR?","",epoch+45000,"N0CALL"),c,epoch+45000);require(!service.next(c,epoch+45000),"Own transmission created a reply loop");
    }
    {
        MessagingService service(4);service.configure(automatic(),epoch);
        service.receive(incoming(" MSG TO:","W9XYZ A STORED MESSAGE"),c,epoch);
        auto ack=service.next(c,epoch);require(ack&&ack->text=="K1ABC ACK","Store-and-forward did not acknowledge storage");service.finished(ack->id,ack->text,c,epoch,true,true);
        const auto stored=service.store()->inbox("STORE");require(stored.size()==1&&stored[0].to=="W9XYZ"&&stored[0].text=="A STORED MESSAGE","MSG TO storage metadata failed");
        service.receive(incoming(" QUERY MSGS","",epoch+15000,"W9XYZ"),c,epoch+15000);auto offer=service.next(c,epoch+15000);require(offer&&offer->text=="W9XYZ YES MSG ID "+std::to_string(stored[0].id),"QUERY MSGS offer failed");service.finished(offer->id,offer->text,c,epoch+15000,true,true);
        service.receive(incoming(" QUERY","MSG "+std::to_string(stored[0].id),epoch+30000,"K2ZZZ"),c,epoch+30000);require(!service.next(c,epoch+30000),"Stored message was delivered to an unauthorized recipient");
        service.receive(incoming(" QUERY","MSG "+std::to_string(stored[0].id),epoch+45000,"W9XYZ"),c,epoch+45000);auto delivery=service.next(c,epoch+45000);require(delivery&&delivery->text=="W9XYZ MSG A STORED MESSAGE FROM K1ABC","Stored message delivery syntax failed");
        require(service.store()->message(stored[0].id)->type=="STORE","Message was marked delivered before TX finished");service.finished(delivery->id,delivery->text,c,epoch+45000,false,true);require(service.store()->message(stored[0].id)->type=="STORE","Interrupted delivery lost the stored message");
        service.receive(incoming(" QUERY","MSG "+std::to_string(stored[0].id),epoch+60000,"W9XYZ"),c,epoch+60000);delivery=service.next(c,epoch+60000);require(delivery.has_value(),"Stored message retry was unavailable");service.finished(delivery->id,delivery->text,c,epoch+60000,true,true);require(service.store()->message(stored[0].id)->type=="DELIVERED","Successful delivery did not commit");
    }
    {
        MessagingService service(5);auto p=automatic();p.groups={"@GROUP"};service.configure(p,epoch);
        InboxItem group;group.type="STORE";group.from="K1ABC";group.to="@GROUP";group.text="GROUP NOTICE";group.utcMs=epoch;const auto id=service.store()->put(group);
        service.receive(incoming(" QUERY MSGS","",epoch,"W9XYZ","@GROUP"),c,epoch);auto offer=service.next(c,epoch);require(offer&&offer->text.find("MSG ID "+std::to_string(id))!=std::string::npos,"Group message was not offered");service.finished(offer->id,offer->text,c,epoch,true,true);
        service.receive(incoming(" QUERY","MSG "+std::to_string(id),epoch+15000,"W9XYZ"),c,epoch+15000);auto delivery=service.next(c,epoch+15000);require(delivery.has_value(),"Group retrieval failed");service.finished(delivery->id,delivery->text,c,epoch+15000,true,true);
        require(!service.store()->nextFor("W9XYZ","@GROUP",epoch+30000)&&service.store()->nextFor("K2ZZZ","@GROUP",epoch+30000).has_value(),"Group receipt was not per recipient");
        require(!service.store()->nextFor("K2ZZZ","@GROUP",epoch+49*3600000LL),"Group storage ignored its 48-hour window");
    }
    {
        MessagingService service(6);service.configure(automatic(),epoch);
        service.receive(incoming(">","W9XYZ>HELLO"),c,epoch);auto relay=service.next(c,epoch);require(relay&&relay->text=="W9XYZ>HELLO *DE* K1ABC","Relay hop/path construction changed");service.finished(relay->id,relay->text,c,epoch,true,true);
        service.receive(incoming(">","SNR? *DE* W9XYZ",epoch+15000,"K2ZZZ"),c,epoch+15000);relay=service.next(c,epoch+15000);require(relay&&relay->text=="K2ZZZ>W9XYZ SNR -12","Relayed command did not return over the reverse path");service.finished(relay->id,relay->text,c,epoch+15000,true,true);
        service.receive(incoming(">","N0CALL>LOOP",epoch+30000),c,epoch+30000);require(!service.next(c,epoch+30000),"Relay loop through our own station was forwarded");
    }
    {
        MessagingService service(7);auto p=automatic();p.heartbeatNetworking=p.heartbeats=p.heartbeatAcks=true;p.heartbeatMinutes=1;service.configure(p,epoch);
        service.receive(incoming(" HEARTBEAT","FN31",epoch,"K1ABC","@HB"),c,epoch);auto ack=service.next(c,epoch);require(ack&&ack->text=="K1ABC HEARTBEAT SNR -12"&&ack->offsetHz>=500&&ack->offsetHz<=1000,"Heartbeat ACK or clear offset failed");service.finished(ack->id,ack->text,c,epoch,true,true);
        service.receive(incoming(" HEARTBEAT","FN31",epoch+15000,"K1ABC","@HB"),c,epoch+15000);require(!service.next(c,epoch+15000),"Heartbeat/allcall cooldown was ignored");
        const auto due=service.status().nextHeartbeatMs;auto blocked=c;blocked.armed=false;require(!service.next(blocked,due),"Unarmed periodic heartbeat transmitted");
        blocked=c;blocked.selectedCall="K1ABC";require(!service.next(blocked,due),"Heartbeat did not pause during a QSO");
        require(!service.next(c,due),"Deselect did not restart the HB interval");const auto resumed=service.status().nextHeartbeatMs;auto hb=service.next(c,resumed);require(hb&&hb->reason=="Heartbeat"&&hb->text=="N0CALL: HEARTBEAT EM73","Scheduled heartbeat was not generated");service.finished(hb->id,hb->text,c,resumed,true,true);require(!service.next(c,resumed+1000),"Missed heartbeat periods caused a burst");
        auto turbo=c;turbo.station.speed=Speed::Turbo;bool rejected=false;try{service.heartbeatNow(turbo,due+2000);}catch(...){rejected=true;}require(rejected,"Turbo accepted heartbeat mode");
    }
    {
        for(const bool automatic:{false,true}) {
            MessagingService service(14);auto prefs=MessagingSettings{};prefs.autoReply=automatic;prefs.watchdogMinutes=0;service.configure(prefs,epoch);
            auto off=c;off.armed=false;off.monitoring=false;service.heartbeatNow(off,epoch);
            require(!service.next(off,epoch),"Unarmed immediate HB authorized TX");
            auto prepared=service.prepare(off,epoch);require(prepared&&prepared->manual&&prepared->text=="N0CALL: HEARTBEAT EM73"&&prepared->offsetHz>=500&&prepared->offsetHz<=1000,"Immediate HB did not prepare composer text and offset with AUTO on/off");
            require(!service.prepare(off,epoch),"Prepared heartbeat duplicated");service.abandon(prepared->id);
            off.station.draft="MY UNSENT TEXT";service.heartbeatNow(off,epoch+1000);require(!service.prepare(off,epoch+1000),"HB overwrote an operator draft");
        }
    }
    {
        MessagingService service(8);auto p=automatic();p.watchdogMinutes=1;service.configure(p,epoch);
        service.receive(incoming(" SNR?"),c,epoch);auto draft=c;draft.station.draft="OPERATOR MESSAGE";require(!service.next(draft,epoch),"AUTO interrupted an operator draft");
        require(!service.next(c,epoch+60001)&&service.status().watchdog,"Idle watchdog did not block TX");service.touch(epoch+60002);auto reply=service.next(c,epoch+60002);require(reply.has_value(),"Operator activity did not reset the watchdog");service.finished(reply->id,reply->text,c,epoch+60002,true,true);
        service.receive(incoming(" GRID?","",epoch+75000),c,epoch+75000);auto changed=c;changed.station.requestedDialHz=7078000;require(!service.next(changed,epoch+75000),"A reply crossed into a different band");
        service.receive(incoming(" SNR?","",epoch+90000),c,epoch+90000);service.cancel();require(service.status().pending.empty()&&!service.status().settings.autoReply&&!service.next(c,epoch+90000),"Halt left automation active");
    }
    // Exact upstream repeat-clock boundaries, with no probabilistic extra slot.
    require(MessagingSettings{}.heartbeatMinutes==0&&MessagingSettings{}.cqMinutes==0,"Fresh repeat defaults are not on demand");
    for(const auto& m:modes)for(const int drift:{-1200,0,1400})for(const int fraction:{0,999,1000,m.periodSeconds*1000-1}) {
        const auto start=epoch/(m.periodSeconds*1000LL)*(m.periodSeconds*1000LL)+fraction;
        MessagingService service(15);auto ctx=c;ctx.station.speed=m.speed;ctx.station.driftMs=drift;service.updateContext(ctx,start);
        auto prefs=automatic();prefs.heartbeats=prefs.cqEnabled=true;prefs.heartbeatMinutes=3;prefs.cqMinutes=7;service.configure(prefs,start,m.speed);
        const auto boundary=((start+drift)/(m.periodSeconds*1000LL)+1)*(m.periodSeconds*1000LL)+1000-drift;
        auto status=service.status();require(status.nextHeartbeatMs==boundary+180000&&status.nextCqMs==boundary+420000,"Repeat deadline differs from strictly next cycle +1 second");
        service.framesPrepared(m.speed,start+1700);status=service.status();require(status.nextHeartbeatMs==boundary+180000,"Frame preparation incorrectly reset HB with upstream feature disabled");
        const auto preparedBoundary=((start+1700+drift)/(m.periodSeconds*1000LL)+1)*(m.periodSeconds*1000LL)+1000-drift;
        require(status.nextCqMs==preparedBoundary+420000,"Frame preparation did not reset CQ");
        service.cancel(false,start+3700,m.speed);status=service.status();const auto stoppedBoundary=((start+3700+drift)/(m.periodSeconds*1000LL)+1)*(m.periodSeconds*1000LL)+1000-drift;
        require(status.settings.autoReply&&status.settings.heartbeats&&status.settings.cqEnabled&&status.nextHeartbeatMs==stoppedBoundary+180000&&status.nextCqMs==stoppedBoundary+420000,"Stop did not reset both timers while preserving modes");
        require(status.settings.heartbeatMinutes==3&&status.settings.cqMinutes==7,"Saved repeat intervals were overwritten");
    }
    {
        MessagingService service(16);auto prefs=automatic();prefs.heartbeats=prefs.cqEnabled=true;prefs.heartbeatMinutes=1;prefs.cqMinutes=2;service.configure(prefs,epoch);
        auto selected=c;selected.selectedCall="K1ABC";service.updateContext(selected,epoch+1000);auto status=service.status();
        require(status.heartbeatPaused&&!status.settings.heartbeats&&!status.settings.cqEnabled&&!status.nextHeartbeatMs&&!status.nextCqMs,"Selection did not remember HB and stop CQ");
        selected.selectedCall="K2ABC";service.updateContext(selected,epoch+2000);require(service.status().heartbeatPaused,"Switching stations lost paused HB");
        service.updateContext(c,epoch+3000);status=service.status();require(!status.heartbeatPaused&&status.settings.heartbeats&&!status.settings.cqEnabled&&status.nextHeartbeatMs>epoch+63000&&!status.nextCqMs,"Deselect restored CQ or failed to restart HB interval");
        service.updateContext(selected,epoch+4000);auto stopped=service.settings();stopped.heartbeats=false;service.configure(stopped,epoch+4100,Speed::Normal,true);service.updateContext(c,epoch+4200);require(!service.status().settings.heartbeats,"Explicit HB stop resurrected a paused timer");
        service.configure(prefs,epoch+4300);service.updateContext(selected,epoch+4400);service.cancel();service.updateContext(c,epoch+5000);require(!service.status().settings.heartbeats,"Shutdown/watchdog cancellation resurrected paused HB");
        prefs.pauseDuringQso=false;service.configure(prefs,epoch+6000);service.updateContext(selected,epoch+7000);status=service.status();require(status.settings.heartbeats&&status.settings.cqEnabled&&!status.heartbeatPaused,"Pause-disabled selection stopped repeat timers");
    }
    {
        MessagingService service(17);auto prefs=automatic();service.configure(prefs,epoch);auto off=c;off.armed=off.monitoring=false;
        service.receive(incoming(" SNR?"),off,epoch);require(!service.next(off,epoch),"AUTO bypassed TX permission");auto prepared=service.prepare(off,epoch);
        require(prepared&&prepared->text=="K1ABC SNR -12","AUTO-on unarmed reply was hidden instead of prepared");service.abandon(prepared->id);
        off.armed=off.radioReady=true;service.heartbeatNow(off,epoch+1000);require(service.next(off,epoch+1000).has_value(),"RX-off guard incorrectly blocked an explicitly enabled outgoing heartbeat");
    }
    const auto occupancy=[](MessagingService& service,const MessagingContext& ctx,int offset,std::int64_t time){Activity a;a.offsetHz=offset;a.utcMs=a.lastUtcMs=time;service.receive(a,ctx,time);};
    for(unsigned seed=0;seed<64;++seed) {
        MessagingService service(seed);auto prefs=automatic();service.configure(prefs,epoch);service.heartbeatNow(c,epoch);auto hb=service.next(c,epoch);
        require(hb&&hb->offsetHz>=500&&hb->offsetHz<1000&&(hb->offsetHz-500)%50==0,"Unoccupied grid trial included 1000 Hz or a non-grid offset");
    }
    for(const int age:{29999,30000,119999}) {
        MessagingService service(0);service.configure(automatic(),epoch);
        for(int offset=500;offset<=1000;offset+=50)occupancy(service,c,offset,epoch);
        service.heartbeatNow(c,epoch+age);auto hb=service.next(c,epoch+age);require(hb.has_value(),"Busy-band HB was rejected instead of falling back");
        require(age<30000?hb->offsetHz==500:hb->offsetHz==700,"Band occupancy did not expire at exactly 30 seconds, or fallback differs from upstream");
    }
    {
        MessagingService service(18);service.configure(automatic(),epoch);auto zero=c;zero.station.offsetHz=0;service.heartbeatNow(zero,epoch);
        require(!service.next(zero,epoch)&&!service.prepare(zero,epoch)&&service.status().pending.size()==1,"Zero-offset heartbeat passed upstream's positive-frequency queue guard");
    }
    bool continuous=false,directed=false,current=false;
    for(unsigned seed=0;seed<256;++seed) {
        MessagingService service(seed);service.configure(automatic(),epoch);
        for(const int offset:{500,550,600,650,700,750,810,915,999})occupancy(service,c,offset,epoch);
        service.heartbeatNow(c,epoch);auto hb=service.next(c,epoch);require(hb&&(hb->offsetHz==500||(hb->offsetHz>=860&&hb->offsetHz<=865)),"Continuous trial selected an occupied channel");continuous|=hb->offsetHz!=500;
        MessagingService exempt(seed);auto prefs=automatic();prefs.heartbeatNetworking=prefs.heartbeatAcks=true;exempt.configure(prefs,epoch);
        auto at=c;at.station.offsetHz=750;
        for(int offset=500;offset<=1000;offset+=50)occupancy(exempt,at,offset,epoch);
        exempt.receive(incoming(" HEARTBEAT","FN31",epoch,"K1ABC","@HB"),at,epoch);auto ack=exempt.next(at,epoch);require(ack&&(ack->offsetHz==500||ack->offsetHz==750),"Current-offset exemption failed");current|=ack->offsetHz==750;
        MessagingService cached(seed);cached.configure(automatic(),epoch);cached.markDirectedOffset(853,epoch);
        for(int offset=500;offset<=1000;offset+=50)occupancy(cached,c,offset,epoch+119999);
        cached.heartbeatNow(c,epoch+119999);hb=cached.next(c,epoch+119999);require(hb&&(hb->offsetHz==500||(hb->offsetHz>=850&&hb->offsetHz<870)),"Directed-cache bucket exemption differs from upstream");directed|=hb->offsetHz!=500;
        cached.abandon(hb->id);cached.heartbeatNow(c,epoch+120000);hb=cached.next(c,epoch+120000);require(hb&&hb->offsetHz==500,"Directed-cache exemption survived its 120-second expiry");
    }
    require(continuous&&directed&&current,"Channel fixtures never exercised continuous search/current/directed exemptions");
    for(int value=-61;value<=61;++value) {
        char text[8];std::snprintf(text,sizeof(text),"%+03d",value);
        require(formatSignalReport(value)==(std::abs(value)>60?std::string{}:std::string(text)),"Signal-report formatting differs from upstream +/-60 range");
    }
    require(StationSettings{}.status=="IDLE <MYIDLE> VERSION <MYVERSION>","Fresh STATUS default differs from upstream");
    {
        MessagingService service(21);auto prefs=automatic();prefs.watchdogMinutes=1;service.configure(prefs,epoch);
        service.receive(incoming(" SNR?","",epoch+60000),c,epoch+60000);
        require(service.status().watchdog&&service.status().pending.empty()&&!service.heard().empty(),"Idle-timeout command queued a delayed response or hid heard activity");
        service.receive(incoming(" MSG","IDLE MESSAGE",epoch+60001),c,epoch+60001);require(service.store()->inbox().empty(),"Idle command processing stored a message unlike upstream's pre-command watchdog gate");
        service.touch(epoch+61000);require(!service.next(c,epoch+61000)&&!service.prepare(c,epoch+61000),"Returning operator replayed an idle-timeout command");
        service.receive(incoming(" SNR?","",epoch+62000),c,epoch+62000);require(service.next(c,epoch+62000).has_value(),"Fresh command after activity did not recover");
    }
    for(const bool whitelist:{false,true}) {
        MessagingService service(22);auto prefs=automatic();prefs.heartbeats=prefs.cqEnabled=true;prefs.heartbeatMinutes=1;prefs.cqMinutes=1;
        if(whitelist)prefs.allow={"K2AAA"};else prefs.block={"K1ABC"};service.configure(prefs,epoch);const auto due=service.status().nextHeartbeatMs;
        service.receive(incoming(" SNR?","",epoch+17000),c,epoch+17000);const auto status=service.status();
        require(!status.settings.cqEnabled&&status.nextCqMs==0&&status.nextHeartbeatMs>due&&status.pending.empty(),"AUTO list filtering incorrectly suppressed displayed-traffic timer resets");
    }
    {
        MessagingService service(23);auto prefs=automatic();prefs.heartbeatNetworking=prefs.heartbeats=prefs.heartbeatAcks=true;prefs.heartbeatMinutes=1;service.configure(prefs,epoch);
        auto selected=c;selected.selectedCall="K1ABC";service.updateContext(selected,epoch);require(service.status().heartbeatPaused,"Turbo fixture did not pause HB first");
        selected.station.speed=Speed::Turbo;service.updateContext(selected,epoch+1000);auto status=service.status();require(!status.settings.heartbeats&&!status.heartbeatPaused&&!status.nextHeartbeatMs,"Turbo retained a hidden HB timer or paused state");
        selected.station.speed=Speed::Normal;selected.selectedCall.clear();service.updateContext(selected,epoch+2000);require(!service.status().settings.heartbeats&&!service.status().nextHeartbeatMs,"Returning from Turbo resurrected HB");
    }
    {
        MessagingService service(24);auto prefs=automatic();prefs.heartbeatNetworking=prefs.heartbeatAcks=true;service.configure(prefs,epoch);
        const auto hb=[&](const std::string& call,std::int64_t when){service.receive(incoming(" HEARTBEAT","FN31",when,call,"@HB"),c,when);auto reply=service.next(c,when);if(reply)service.finished(reply->id,reply->text,c,when,true,true);return reply.has_value();};
        require(hb("K1ABC",epoch)&&hb("K1ABC/P",epoch+1000),"Allcall cooldown merged distinct full/portable callsigns");
        require(!hb("K1ABC",epoch+899999)&&hb("K1ABC",epoch+900000),"Allcall cooldown did not expire at exactly fifteen minutes");
    }
    {
        MessagingService service(25);service.configure(automatic(),epoch);service.receive(incoming(" SNR","-12",epoch,"W9XYZ"),c,epoch);
        const auto query=[&](const std::string& call,int step){const auto when=epoch+step*1000;service.receive(incoming(" QUERY CALL","W9XYZ?",when,call,"@ALLCALL"),c,when);auto reply=service.next(c,when);if(reply)service.finished(reply->id,reply->text,c,when,true,true);return reply.has_value();};
        require(query("K1AAA",1)&&query("K2BBB",2)&&query("K3CCC",3)&&query("K4DDD",4),"Normal allcall cache fixture failed");
        require(!query("K1AAA",5)&&query("K5EEE",6)&&query("K2BBB",7)&&!query("K1AAA",8),"Allcall cache did not match upstream's cost-25 capacity-100 LRU behavior");
    }
    {
        MessagingService service(26);auto prefs=automatic();prefs.heartbeatNetworking=prefs.heartbeatAcks=true;service.configure(prefs,epoch);
        for(int i=0;i<21;++i){const auto when=epoch+i*1000;const auto call="K1A"+std::string(1,char('A'+i));service.receive(incoming(" HEARTBEAT","FN31",when,call,"@HB"),c,when);auto reply=service.next(c,when);require(reply.has_value(),"HB weighted-cache fixture failed");service.finished(reply->id,reply->text,c,when,true,true);}
        service.receive(incoming(" HEARTBEAT","FN31",epoch+22000,"K1AA","@HB"),c,epoch+22000);require(service.next(c,epoch+22000).has_value(),"Heartbeat cost-5 cache did not evict the twenty-first old entry");
    }
    {
        MessagingService service(27);service.configure(automatic(),epoch);
        for(int i=0;i<20;++i)service.receive(incoming(" SNR","-12",epoch,"K1A"+std::string(1,char('A'+i))),c,epoch);
        service.receive(incoming(" HEARING?","",epoch+1000,"K2ZZZ"),c,epoch+1000);auto reply=service.next(c,epoch+1000);
        require(reply&&reply->text=="K2ZZZ HEARING K1AA K1AB K1AC K1AD","HEARING tie order differs from upstream QMap/stable sort");
        auto extreme=incoming(" SNR","+60",epoch+2000,"W9XYZ");extreme.snr=60;service.finished(reply->id,reply->text,c,epoch+1000,true,true);service.receive(extreme,c,epoch+2000);
        service.receive(incoming(" QUERY CALL","W9XYZ?",epoch+3000,"K2ZZZ"),c,epoch+3000);reply=service.next(c,epoch+3000);require(reply&&reply->text=="K2ZZZ YES +60 (NOW)","QUERY CALL silently clipped an embedded signal report to 31");
    }
    {
        InboxItem item;item.from="K1ABC/P";item.to="N0CALL";
        require(matchesInboxCall(item,"")&&matchesInboxCall(item," k1abc ")&&matchesInboxCall(item,"N0CALL")&&!matchesInboxCall(item,"K2DEF"),"Inbox filter lost full/base callsign or case normalization");
        item.to="@GROUP";require(matchesInboxCall(item,"@group")&&!matchesInboxCall(item,"@other"),"Inbox group scope matched an unrelated group");
    }
    require(oneLine("CQ\n FM18FW\r\nTEST")=="CQ FM18FW TEST","Logical message newline normalization failed");
    require(wireText("HELLO  WORLD\nNEXT")=="HELLO  WORLD NEXT","Significant on-air whitespace was collapsed");
    std::filesystem::remove_all(path);
    {
        MessagingService service(44);auto prefs=automatic();prefs.confirmation=true;service.configure(prefs,epoch);const auto ctx=context();
        service.receive(incoming(" SNR?"),ctx,epoch);auto pending=service.status().pending.front();auto notices=service.pollApprovals(epoch);
        require(notices.size()==1&&notices[0].resolution==ApprovalResolution::Request&&notices[0].request.id==pending.id,"New approval request was not published exactly once");require(service.pollApprovals(epoch+1).empty(),"Approval request repeated on refresh");
        std::atomic<bool> go=false;std::atomic<int> resolved=0;
        std::jthread local([&]{while(!go.load())std::this_thread::yield();resolved+=service.approve(pending.id,false,epoch+1000,false,true);});
        std::jthread remote([&]{while(!go.load())std::this_thread::yield();resolved+=service.approve(pending.id,true,epoch+1000,true,true);});go=true;local.join();remote.join();
        require(resolved==1,"Local/remote confirmation race resolved twice");notices=service.pollApprovals(epoch+1001);require(notices.size()==1&&(notices[0].resolution==ApprovalResolution::Confirmed||notices[0].resolution==ApprovalResolution::Expired),"Race produced duplicate or missing confirmation resolution");require(!service.approve(pending.id,true,epoch+1002,true,true),"Already resolved confirmation was replayed");service.cancel();service.pollApprovals(epoch+2000);
        service.receive(incoming(" SNR?","",epoch+120000),ctx,epoch+120000);pending=service.status().pending.front();service.pollApprovals(epoch+120000);notices=service.pollApprovals(pending.approvalDeadlineMs);require(notices.size()==1&&notices[0].resolution==ApprovalResolution::Expired&&!service.approve(pending.id,true,pending.approvalDeadlineMs,true,true),"Exact-deadline confirmation was accepted or not expired");require(service.pollApprovals(epoch+300000).empty(),"Expired confirmation repeated");
        service.receive(incoming(" SNR?","",epoch+400000),ctx,epoch+400000);service.pollApprovals(epoch+400000);service.cancel();notices=service.pollApprovals(epoch+400001);require(notices.size()==1&&notices[0].resolution==ApprovalResolution::Expired,"Halt left an orphan remote confirmation");
    }
    std::cout<<"Inbox persistence, AUTO/HB/ACK, relay, store-forward, approval, guards and logging: PASS\n";
}
