// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Messaging.h"
#include <cstdlib>
#include <iostream>
#include <string>

using namespace js8pro;
namespace {
constexpr std::int64_t now=1700000000000LL;
void require(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
MessagingContext context(){MessagingContext c;c.station.settings={"N0CALL","EM73AA","DIPOLE","READY"};c.armed=c.monitoring=c.radioReady=true;return c;}
MessagingSettings settings(){MessagingSettings p;p.autoReply=true;p.watchdogMinutes=0;return p;}
Activity incoming(std::string cmd,std::string payload,std::int64_t time,const std::string& from="K2ZZZ",const std::string& to="N0CALL"){
    Activity a;a.messageId=time;a.utcMs=a.lastUtcMs=time;a.from=from;a.to=to;a.command=std::move(cmd);a.payload=std::move(payload);a.complete=true;a.snr=-12;return a;
}
void finish(MessagingService& s,const PendingMessage& p,const MessagingContext& c,std::int64_t time,bool complete=true){s.finished(p.id,p.text,c,time,complete,true,p.text);}
void relayStored(){
    auto c=context();MessagingService s(31);s.configure(settings(),now);
    InboxItem item;item.type="STORE";item.to="W9XYZ/P";item.from="K1ABC";item.text="  FIELD  REPORT  ";item.utcMs=now;
    const auto id=s.store()->put(item);const auto query="QUERY MSG "+std::to_string(id);
    s.receive(incoming(">",query+" *DE* K3BAD",now),c,now);
    require(!s.next(c,now),"Relayed QUERY exposed another recipient's private message");
    for(const auto& token:{std::string("0"),std::to_string(id)+"X",std::string("9223372036854775808")}){
        s.receive(incoming(">","QUERY MSG "+token+" *DE* W9XYZ/P",now+1000),c,now+1000);
        require(!s.next(c,now+1000),"Malformed relayed message ID was accepted");
    }
    s.receive(incoming(">",query+" *DE* W9XYZ/P",now+2000),c,now+2000);
    auto p=s.next(c,now+2000);
    require(p&&p->text=="K2ZZZ>W9XYZ/P MSG FIELD  REPORT FROM K1ABC","Relay return markers prevented stored-message retrieval or changed its reply path/text");
    finish(s,*p,c,now+2000,false);require(s.store()->message(id)->type=="STORE","Failed relay delivery marked a stored message delivered");
    s.receive(incoming(">",query+" VIA W9XYZ/P",now+3000),c,now+3000);p=s.next(c,now+3000);
    require(p&&p->deliveryId==id&&p->recipient=="W9XYZ/P","VIA query lost the original recipient's delivery bookkeeping");
    finish(s,*p,c,now+3000);require(s.store()->message(id)->type=="DELIVERED","Successful relay delivery did not complete the stored message");
    for(const auto& m:modes){
        // Exercise real packed JS8 frames and CRC/compound assembly, without PCM
        // devices, network sockets or a radio. Preserve the original wire codec.
        MessagingService wire(35);wire.configure(settings(),now,m.speed);auto ctx=c;ctx.station.speed=m.speed;
        const auto stored=wire.store()->put(item);
        const auto frames=encodeMessage({"K2ZZZ","FN31",{},{}},"N0CALL>QUERY MSG "+std::to_string(stored)+" *DE* W9XYZ/P",m.speed);
        MessageEngine assembly;std::optional<Activity> last;int slot=0;
        for(const auto& frame:frames){
            JS8::Event::Decoded d{slot*m.periodSeconds,-12,.2f,1500,frame.packed,frame.bits,1.f,int(m.speed)};
            const auto when=now+slot++*m.periodSeconds*1000LL;last=assembly.accept(d,when);require(last.has_value(),"Relay wire frame was discarded");wire.receive(*last,ctx,when);
        }
        require(last&&last->complete&&last->checksumValid&&last->sequenceValid,"Relay query failed real frame/CRC assembly");
        const auto response=wire.next(ctx,last->lastUtcMs);
        require(response&&response->text=="K2ZZZ>W9XYZ/P MSG FIELD  REPORT FROM K1ABC","Packed multi-frame relay request did not produce the compatible reply");
        MessageEngine replyAssembly;std::optional<Activity> reply;slot=0;
        for(const auto& frame:encodeMessage(ctx.station.settings,response->text,m.speed)){
            JS8::Event::Decoded d{slot*m.periodSeconds,-12,.2f,1500,frame.packed,frame.bits,1.f,int(m.speed)};
            reply=replyAssembly.accept(d,now+slot++*m.periodSeconds*1000LL);
        }
        require(reply&&reply->complete&&reply->checksumValid&&reply->sequenceValid&&reply->to=="K2ZZZ"&&reply->command==">","Relay reply did not encode into valid return-hop frames");
    }
}
void relayAliases(){
    auto c=context();MessagingService s(32);s.configure(settings(),now);
    s.receive(incoming(">","? *DE* W9XYZ",now),c,now);auto p=s.next(c,now);
    require(p&&p->text=="K2ZZZ>W9XYZ SNR -12"&&s.store()->inbox().empty(),"Relayed SNR query alias was stored/ACKed instead of answered");finish(s,*p,c,now);
    s.receive(incoming(">","NACK *DE* W9XYZ",now+1000),c,now+1000);
    require(!s.next(c,now+1000)&&s.store()->inbox().empty(),"Relayed nonreply command generated an inbox message or ACK loop");
    s.receive(incoming(">","QUERY MSGS? *DE* W9XYZ",now+2000),c,now+2000);p=s.next(c,now+2000);
    require(p&&p->text=="K2ZZZ>W9XYZ NO","Multiword relay query alias was not recognized");finish(s,*p,c,now+2000);
    s.receive(incoming(">","WEATHER REPORT *DE* W9XYZ",now+3000),c,now+3000);p=s.next(c,now+3000);
    require(p&&p->text=="K2ZZZ>W9XYZ ACK"&&s.store()->unreadCount()==1,"Ordinary relayed text no longer reaches the inbox");finish(s,*p,c,now+3000);
    auto prefs=settings();prefs.autoReply=false;s.configure(prefs,now+4000);
    s.receive(incoming(">","? *DE* W9XYZ",now+4000),c,now+4000);
    require(!s.next(c,now+4000),"Relayed alias bypassed AUTO permission");p=s.prepare(c,now+4000);
    require(p&&p->text=="K2ZZZ>W9XYZ SNR -12","AUTO-off relayed alias did not stage for operator review");s.abandon(p->id);
}
void queryIdentity(){
    auto c=context();MessagingService s(33);s.configure(settings(),now);
    s.receive(incoming(" SNR","-12",now,"W9XYZ/P"),c,now);
    s.receive(incoming(" QUERY CALL","W9XYZ/M?",now+1000),c,now+1000);
    require(!s.next(c,now+1000),"QUERY CALL confused two distinct portable callsigns");
    s.receive(incoming(" QUERY CALL","W9XYZ?",now+2000),c,now+2000);auto p=s.next(c,now+2000);
    require(p&&p->text=="K2ZZZ YES -12 (NOW)","Base-callsign query did not find its heard portable callsign");finish(s,*p,c,now+2000);
    s.receive(incoming(" QUERY CALL","W9XYZ/P?",now+3000),c,now+3000);p=s.next(c,now+3000);
    require(p&&p->text=="K2ZZZ YES -12 (NOW)","Exact portable callsign query was not answered");
}
void inboxSelection(){
    MessageStore store;InboxItem i;i.type="STORE";i.from="N0CALL";i.to="W9XYZ";i.text="BASE";i.utcMs=now;
    const auto base=store.put(i);i.to="W9XYZ/P";i.text=" \t\r\n ";store.put(i);i.text="PORTABLE";const auto exact=store.put(i);
    auto offer=store.nextFor("W9XYZ/P","",now);
    require(offer&&offer->id==exact,"Exact portable-callsign message did not take precedence over a base-call or blank message");
    store.delivered(exact,"W9XYZ/P");offer=store.nextFor("W9XYZ/P","",now);
    require(offer&&offer->id==base,"Base-call fallback did not resume after exact delivery");store.delivered(base,"W9XYZ/P");
    require(!store.nextFor("W9XYZ/P","",now),"Whitespace-only private message was offered");
    i.to="@TEAM";i.text="EXPIRED";i.utcMs=now-48*3600000LL;store.put(i);
    i.text=" \t\r\n ";i.utcMs=now;store.put(i);
    i.text="GROUP";i.utcMs=now-48*3600000LL+1000;const auto fresh=store.put(i);
    offer=store.nextFor("K3ABC","@TEAM",now);
    require(offer&&offer->id==fresh,"Group offer included an expired-boundary or whitespace-only message");
    store.delivered(fresh,"K3ABC");require(!store.nextFor("K3ABC","@TEAM",now)&&store.nextFor("K4ABC","@TEAM",now).has_value(),"Group receipt was not isolated to its recipient");
}
void heartbeatBuffers(){
    auto c=context();auto prefs=settings();prefs.heartbeatNetworking=prefs.heartbeatAcks=true;
    {
        MessagingService s(38);s.configure(prefs,now);MessageEngine assembly;
        const auto frames=encodeMessage({"EA/W9XYZ","FN31",{},{}},"K4ABC MSG A LONG MESSAGE WITH A COMPOUND CALLSIGN HEADER",Speed::Normal);
        require(frames.size()>1,"Compound-header fixture has no continuation");
        JS8::Event::Decoded d{0,-12,.2f,1500,frames.front().packed,frames.front().bits,1.f,0};
        require(!unpackFrame(d).heartbeat&&!unpackFrame(d).compound.empty(),"Compound-header fixture does not open an upstream buffer");
        const auto header=assembly.accept(d,now);
        require(header&&!header->complete&&header->command.empty(),"Compound-header fixture already knows its directed command");
        s.receive(*header,c,now);s.receive(incoming(" HEARTBEAT","FN31",now+1000,"K1ABC","@HB"),c,now+1000);
        require(s.status().pending.empty(),"HB ACK ignored an open compound-callsign header before its command was known");
        auto expired=*header;expired.missingFrame=true;s.receive(expired,c,now+2000);
        s.receive(incoming(" HEARTBEAT","FN31",now+3000,"K1ABC","@HB"),c,now+3000);
        require(s.next(c,now+3000).has_value(),"Compound-header expiry did not restore heartbeat ACKs");
    }
    for(const auto& destination:{std::string("K4ABC"),std::string("@TEAM")}){
        MessagingService s(34);s.configure(prefs,now);
        auto partial=incoming(" MSG","PARTIAL",now,"W9XYZ",destination);partial.complete=false;s.receive(partial,c,now);
        s.receive(incoming(" HEARTBEAT","FN31",now+1000,"K1ABC","@HB"),c,now+1000);
        require(s.status().pending.empty(),"HB ACK was queued while another directed-message buffer was open");
        s.receive(incoming(" SNR?","",now+2000),c,now+2000);auto p=s.next(c,now+2000);
        require(p&&p->reason!="Heartbeat ACK","An unrelated buffer incorrectly blocked an ordinary direct reply");finish(s,*p,c,now+2000);
        partial.missingFrame=true;s.receive(partial,c,now+3000);
        s.receive(incoming(" HEARTBEAT","FN31",now+4000,"K1ABC","@HB"),c,now+4000);p=s.next(c,now+4000);
        require(p&&p->reason=="Heartbeat ACK","Missing-frame cleanup left heartbeat replies blocked");finish(s,*p,c,now+4000);
        partial.missingFrame=false;partial.messageId++;s.receive(partial,c,now+5000);
        partial.complete=true;s.receive(partial,c,now+6000);
        s.receive(incoming(" HEARTBEAT","FN31",now+7000,"K5ABC","@HB"),c,now+7000);p=s.next(c,now+7000);
        require(p&&p->reason=="Heartbeat ACK","Completed third-party buffer left heartbeat replies blocked");finish(s,*p,c,now+7000);
        partial.complete=false;partial.messageId++;s.receive(partial,c,now+8000);
        s.receive(incoming(" HEARTBEAT","FN31",now+98000,"K6ABC","@HB"),c,now+98000);p=s.next(c,now+98000);
        require(p&&p->reason=="Heartbeat ACK","An expired receive buffer permanently inhibited heartbeat ACKs");finish(s,*p,c,now+98000);
        partial.messageId++;s.receive(partial,c,now+99000);s.cancel(false,now+100000);
        s.receive(incoming(" HEARTBEAT","FN31",now+101000,"K7ABC","@HB"),c,now+101000);p=s.next(c,now+101000);
        require(p&&p->reason=="Heartbeat ACK","Cancelled receive buffers were retained by heartbeat policy");
    }
}
void queueOrder(){
    auto c=context();MessagingService s(36);s.configure(settings(),now);
    s.receive(incoming(" SNR?","",now,"K1ABC"),c,now);
    s.receive(incoming(">","W9XYZ>RELAY TEXT",now+1000),c,now+1000);
    InboxItem item;item.type="STORE";item.to="K3ABC";item.from="N0CALL";item.text="STORED TEXT";item.utcMs=now;
    const auto id=s.store()->put(item);
    s.receive(incoming(" QUERY","MSG "+std::to_string(id),now+2000,"K3ABC"),c,now+2000);
    auto p=s.next(c,now+2000);require(p&&p->reason=="Stored message"&&p->priority==messagePriorityNormal,"Newest normal-priority reply was not selected first");finish(s,*p,c,now+2000);
    p=s.next(c,now+3000);require(p&&p->reason=="Relay"&&p->priority==messagePriorityNormal,"Relay reply did not share the normal priority tier");finish(s,*p,c,now+3000);
    p=s.next(c,now+4000);require(p&&p->text=="K1ABC SNR -12"&&p->priority==messagePriorityNormal,"Earlier normal reply disappeared from the timestamp-ordered queue");
    MessagingService heartbeat(37);auto prefs=settings();prefs.heartbeats=prefs.heartbeatNetworking=prefs.heartbeatAcks=true;prefs.heartbeatMinutes=1;heartbeat.configure(prefs,now);
    const auto due=heartbeat.status().nextHeartbeatMs;auto unarmed=c;unarmed.armed=false;
    require(!heartbeat.next(unarmed,due),"Queue-order fixture bypassed TX permission");
    heartbeat.receive(incoming(" HEARTBEAT","FN31",due+1,"K1ABC","@HB"),c,due+1);
    p=heartbeat.next(c,due+1);require(p&&p->reason=="Heartbeat ACK"&&p->priority==messagePriorityLow+1,"Newer equal-priority HB ACK was not selected first");finish(heartbeat,*p,c,due+1);
    p=heartbeat.next(c,due+2);require(p&&p->reason=="Heartbeat"&&p->priority==messagePriorityLow+1,"Earlier heartbeat disappeared after its newer ACK");
    MessagingService staged(39);auto manual=settings();manual.autoReply=false;staged.configure(manual,now);
    staged.receive(incoming(" SNR?","",now,"K1ABC"),c,now);
    staged.receive(incoming(" GRID?","",now+1000),c,now+1000);
    require(!staged.next(c,now+1000),"Timestamp ordering bypassed AUTO permission");
    p=staged.prepare(c,now+1000);require(p&&p->text=="K2ZZZ GRID EM73AA","Operator-reviewed replies used a different timestamp order");staged.abandon(p->id);
    p=staged.prepare(c,now+2000);require(p&&p->text=="K1ABC SNR -12","Earlier operator-reviewed reply was lost");
    MessagingService drifted(40);drifted.configure(settings(),now);
    drifted.receive(incoming(" SNR?","",now,"K1ABC"),c,now);
    auto corrected=c;corrected.station.driftMs=-2000;
    drifted.receive(incoming(" GRID?","",now+1000),corrected,now+1000);
    p=drifted.next(corrected,now+1000);
    require(p&&p->text=="K1ABC SNR -12","Equal-priority ordering ignored the upstream drift-adjusted enqueue clock");
    MessagingService approval(41);auto confirm=settings();confirm.confirmation=true;approval.configure(confirm,now);
    approval.receive(incoming(" SNR?","",now,"K1ABC"),c,now);
    approval.receive(incoming(" GRID?","",now+1000),c,now+1000);
    const auto requests=approval.status().pending;
    require(requests.size()==2&&approval.approve(requests[1].id,true,now+2000)&&approval.approve(requests[0].id,true,now+3000),"Approval-order fixture did not accept both replies");
    p=approval.next(c,now+3000);
    require(p&&p->text=="K1ABC SNR -12","Confirmed reply kept request time instead of its actual approval/enqueue time");
}
}
int main(int argc,char** argv){
    require(argc==2,"Specify a parity regression case");const std::string name=argv[1];
    if(name=="relay-stored-query")relayStored();else if(name=="relay-command-aliases")relayAliases();else if(name=="query-callsign-identity")queryIdentity();else if(name=="inbox-selection")inboxSelection();else if(name=="heartbeat-open-buffer")heartbeatBuffers();else if(name=="tx-queue-order")queueOrder();else require(false,"Unknown parity regression case");
    std::cout<<name<<": PASS\n";
}
