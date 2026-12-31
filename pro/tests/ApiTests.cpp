// SPDX-License-Identifier: GPL-3.0-or-later
#include "network/Api.h"
#include "Message.hpp"
#include "core/Version.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <boost/asio.hpp>
#include <thread>
#include <iostream>
namespace asio=boost::asio;using tcp=asio::ip::tcp;using udp=asio::ip::udp;using namespace js8pro;
static_assert(QT_VERSION_MAJOR==6);
void require(bool value,const char* reason){if(!value){std::cerr<<reason<<'\n';std::exit(1);}}
template<class F>void until(F f,const char* reason){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);bool ready=false;while(!(ready=f())&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(5));require(ready,reason);}
struct Reader{tcp::socket& socket;std::string input;QJsonObject read(){until([&]{if(input.find('\n')!=std::string::npos)return true;if(socket.available()){std::array<char,8192>b;input.append(b.data(),socket.read_some(asio::buffer(b)));}return input.find('\n')!=std::string::npos;},"API response timeout");const auto n=input.find('\n');const auto bytes=input.substr(0,n);input.erase(0,n+1);return QJsonDocument::fromJson(QByteArray::fromStdString(bytes)).object();}};
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);asio::io_context io;tcp::acceptor port(io,{asio::ip::address_v4::loopback(),0});const auto tcpPort=port.local_endpoint().port();port.close();
    udp::socket peer(io,{asio::ip::address_v4::loopback(),0});ApiService api;ApiSettings cfg;cfg.tcp=cfg.udp=cfg.acceptTcp=cfg.acceptUdp=true;cfg.tcpPort=tcpPort;cfg.udpPort=peer.local_endpoint().port();api.configure(cfg);
    tcp::socket a(io),b(io);a.connect({asio::ip::address_v4::loopback(),tcpPort});b.connect({asio::ip::address_v4::loopback(),tcpPort});Reader ra{a},rb{b};
    const auto packet=Message("STATION.GET_CALLSIGN","",{{"_ID",101}}).toJson();asio::write(a,asio::buffer(packet.data(),packet.size()/2));std::this_thread::sleep_for(std::chrono::milliseconds(30));require(api.poll().empty(),"TCP processed a partial JSON line");
    const auto tail=packet.mid(packet.size()/2)+"\n"+Message("MODE.GET_SPEED","",{{"_ID",102}}).toJson()+"\n";asio::write(a,asio::buffer(tail.constData(),tail.size()));
    std::vector<ApiRequest> requests;until([&]{auto p=api.poll();requests.insert(requests.end(),p.begin(),p.end());return requests.size()==2;},"Split/coalesced TCP requests lost");
    ApiState state;state.station.settings={"N0CALL","EM73AA","DIPOLE","READY"};state.store=std::make_shared<MessageStore>();state.station.speed=Speed::Slow;
    for(const auto& r:requests)api.respond(r,state);const auto first=ra.read(),second=ra.read();require(first["type"]=="STATION.CALLSIGN"&&first["value"]=="N0CALL"&&first["params"].toObject()["_ID"].toInt()==101,"Callsign response/correlation changed");require(second["params"].toObject()["SPEED"].toInt()==4,"Sparse Slow mode ID changed");require(!b.available(),"Correlated response leaked to another TCP client");
    ApiRequest lastRequest;
    const auto send=[&](const QString& type,const QVariantMap& params,int id,const QString& value={}){auto p=params;p["_ID"]=id;const auto data=Message(type,value,p).toJson()+"\n";asio::write(a,asio::buffer(data.constData(),data.size()));std::vector<ApiRequest> q;until([&]{auto r=api.poll();q.insert(q.end(),r.begin(),r.end());return !q.empty();},"Query was not dispatched");lastRequest=q.front();api.respond(lastRequest,state);return ra.read();};
    require(send("RIG.GET_FREQ",{},103)["params"].toObject()["FREQ"].toInteger()==14079500,"Rig frequency/offset schema changed");
    {
        Activity newest;newest.offsetHz=1500;newest.dialHz=14078000;newest.lastUtcMs=1700000002000LL;newest.speed=Speed::Normal;newest.frameText="NEW NORMAL FRAME";newest.snr=-7;
        auto old=newest;old.lastUtcMs-=1000;old.speed=Speed::Slow;old.frameText="OLD SLOW FRAME";old.snr=-20;
        for(const auto& order:std::vector<std::vector<Activity>>{{newest,old},{old,newest}}){
            state.band=order;const auto snapshot=send("RX.GET_BAND_ACTIVITY",{},150)["params"].toObject()["1500"].toObject();
            require(snapshot["TEXT"]=="NEW NORMAL FRAME"&&snapshot["SNR"].toInt()==-7&&snapshot["UTC"].toInteger()==newest.lastUtcMs&&snapshot["FREQ"].toInteger()==14079500,"Band API snapshot chose an older speed instead of the latest decoded frame at this offset");
        }
        state.band.clear();
    }
    const auto stored=send("INBOX.STORE_MESSAGE",{{"CALLSIGN","K1ABC"},{"TEXT","MESSAGE  WITH SPACES"}},104);require(stored["type"]=="INBOX.MESSAGE"&&state.store->inbox().size()==1,"API inbox storage failed");
    const auto list=send("INBOX.GET_MESSAGES",{},105);require(list["params"].toObject()["MESSAGES"].toArray().size()==1,"API inbox listing failed");
    require(apiBoolean("true")&&apiBoolean("1")&&apiBoolean("yes")&&!apiBoolean("FALSE")&&!apiBoolean("0")&&!apiBoolean(""),"Fork API boolean conversion changed");
    const auto deselected=send("STATION.DESELECT",{},106);require(deselected["type"]=="STATION.DESELECT"&&deselected["params"].toObject()["_ID"].toInt()==106,"Deselect acknowledgement/id echo missing");
    const auto cleared=send("STATION.CLEAR_TEXT",{},107);require(cleared["type"]=="STATION.CLEAR_TEXT"&&cleared["params"].toObject()["_ID"].toInt()==107,"Clear-text acknowledgement/id echo missing");
    require(!b.available(),"Fork command acknowledgement leaked to another client");
    state.spot=false;require(!send("STATION.GET_SPOT",{},108)["params"].toObject()["value"].toBool(),"SPOT false snapshot changed");
    state.spot=true;const auto spotSet=send("STATION.SET_SPOT",{},109,"true");require(spotSet["type"]=="STATION.SPOT"&&spotSet["params"].toObject()["value"].toBool(),"SPOT setter response schema changed");
    state.tuning=true;require(send("RIG.SET_TUNE",{},110,"true")["params"].toObject()["value"].toBool(),"Accepted TUNE response is not true");
    state.tuning=false;state.commandError="Cannot tune while TX is off";const auto refused=send("RIG.SET_TUNE",{},111,"true");require(refused["type"]=="RIG.SET_TUNE"&&!refused["params"].toObject()["value"].toBool()&&refused["params"].toObject()["ERROR"]=="Cannot tune while TX is off","TX-off tune refusal lost the fork schema");state.commandError.clear();
    state.armed=true;require(send("RIG.TX_HALT",{},112)["params"].toObject()["value"].toBool(),"Halt acknowledgement did not retain TX permission state");
    require(send("STATION.VERSION",{},120)["params"].toObject()["VERSION"]==JS8PRO_VERSION,"Version query does not identify Pro");
    require(!send("STATION.GET_OS",{},121)["params"].toObject()["OS_KERNEL"].toString().isEmpty(),"OS telemetry missing");
    state.multiDecoder=true;auto multiAck=send("STATION.SET_MULTI_DECODER",{},119,"true");require(multiAck["type"]=="STATION.SET_MULTI_DECODER"&&multiAck["params"].toObject()["MULTI_DECODER"].toBool()&&multiAck["params"].toObject()["DEPRECATED"].toBool(),"Deprecated MULTI compatibility acknowledgement changed");state.multiDecoder=false;require(!send("STATION.SET_MULTI_DECODER",{},119,"false")["params"].toObject()["MULTI_DECODER"].toBool(),"MULTI compatibility endpoint falsely claims always-on decoding");
    state.ptt=false;state.transmittingText="STALE DRAFT";const auto pttOff=send("RIG.GET_PTT",{},122);require(pttOff["type"]=="RIG.PTT_STATUS"&&!pttOff["params"].toObject()["PTT"].toBool()&&pttOff["params"].toObject()["MESSAGE"].toString().isEmpty(),"PTT-off snapshot exposes a stale message");
    state.ptt=true;state.transmittingText="N0CALL: K1ABC TEST";const auto pttOn=send("RIG.GET_PTT",{},123)["params"].toObject();require(pttOn["PTT"].toBool()&&pttOn["MESSAGE"]=="N0CALL: K1ABC TEST","PTT message snapshot missing");state.ptt=false;
    state.queueDepth=3;require(send("TX.GET_QUEUE_DEPTH",{},124)["params"].toObject()["DEPTH"].toInt()==3,"Queue depth is not a message count");
    auto& settings=state.messaging.settings;settings.autoReply=true;settings.heartbeatNetworking=true;settings.heartbeatAcks=true;settings.heartbeatMinutes=15;settings.heartbeats=true;settings.confirmation=true;settings.avoidAllcall=true;settings.groups={"@TEST","@REGION"};state.messaging.nextHeartbeatMs=1700000100000LL;state.monitoring=true;state.station.speed=Speed::Turbo;
    const auto config=send("STATION.GET_CONFIG",{},125);const auto cp=config["params"].toObject();require(config["type"]=="STATION.CONFIG"&&cp["AUTO_REPLY"].toBool()&&cp["JS8HB"].toBool()&&cp["HBACK"].toBool()&&cp["HB_INTERVAL"].toInt()==15&&cp["HB_TIMER_ACTIVE"].toBool()&&cp["MONITOR"].toBool()&&cp["TX_ENABLED"].toBool()&&cp["SPEED"].toInt()==2&&!cp["CAN_HB"].toBool()&&cp["AUTOREPLY_CONFIRMATION"].toBool()&&cp["MY_GROUPS"].toArray().size()==2&&cp["AVOID_ALLCALL"].toBool(),"Configuration snapshot fields changed");
    for(const auto& [command,key]:std::vector<std::pair<QString,QString>>{{"STATION.SET_AUTO_REPLY","AUTO_REPLY"},{"STATION.SET_JS8HB","JS8HB"},{"STATION.SET_HBACK","HBACK"},{"STATION.SET_HB_TIMER","HB_TIMER_ACTIVE"},{"STATION.SET_AVOID_ALLCALL","AVOID_ALLCALL"}}){const auto ack=send(command,{},126,"true");require(ack["type"]==command&&ack["params"].toObject()[key].toBool(),"Configuration setter schema changed");}
    require(send("STATION.SET_AUTOREPLY_CONFIRMATION",{},127,"true")["type"]=="STATION.AUTOREPLY_CONFIRMATION","Confirmation setter response name changed");
    require(send("STATION.SET_HB_INTERVAL",{{"INTERVAL",15}},128)["params"].toObject()["HB_INTERVAL"].toInt()==15,"HB interval is not minutes");
    require(send("STATION.SEND_HB",{},129)["type"]=="STATION.SEND_HB","Immediate heartbeat acknowledgement missing");
    const auto groups=send("STATION.SET_GROUPS",{{"GROUPS",QVariantList{"@TEST","@REGION"}}},130);require(groups["params"].toObject()["GROUPS"].toArray().size()==2&&lastRequest.lists.at("GROUPS")==settings.groups,"JSON group list lost its array/string types");
    send("STATION.SET_GROUPS",{{"GROUPS",QVariantList{42,"@TEST"}}},131);require(!lastRequest.lists.contains("GROUPS"),"Non-string group list accepted as valid");
    state.filterCenterHz=1750;state.station.filterWidthHz=400;state.station.filterEnabled=true;
    for(const auto& command:{"RX.GET_FILTER","RX.SET_FILTER"}){const auto filter=send(command,{},132);require(filter["type"]=="RX.FILTER"&&filter["params"].toObject()["CENTER"].toInt()==1750&&filter["params"].toObject()["WIDTH"].toInt()==400&&filter["params"].toObject()["ENABLED"].toBool(),"Filter snapshot fields changed");}
    require(send("RX.SET_FILTER_ENABLED",{},133,"true")["params"].toObject()["ENABLED"].toBool(),"Filter enabled acknowledgement missing");
    state.commandError="Cannot change speed while transmitting";const auto speedError=send("MODE.SET_SPEED",{{"SPEED",0}},134);require(speedError["type"]=="MODE.SET_SPEED"&&speedError["params"].toObject()["SPEED"].toInt()==2&&speedError["params"].toObject()["ERROR"]=="Cannot change speed while transmitting","Active speed-change refusal schema changed");state.commandError.clear();require(send("MODE.SET_SPEED",{{"SPEED",2}},135)["type"]=="MODE.SPEED","Original upstream speed-set success schema changed");
    // Deterministic channel query fixtures: mode bandwidth, overlapping zones,
    // latest signal at a shared offset, exact expiry, edge clipping and empty gaps.
    state.nowMs=1700000000000LL;state.band.clear();
    auto free=send("RX.GET_FREE_OFFSETS",{},140)["params"].toObject();require(free["BANDWIDTH"].toInt()==160&&free["FREE"].toArray().size()==1&&free["FREE"].toArray()[0].toObject()["WIDTH"].toInt()==2000,"Empty passband is not free");
    Activity occupied;occupied.offsetHz=1000;occupied.speed=Speed::Turbo;occupied.lastUtcMs=state.nowMs;state.band={occupied};
    free=send("RX.GET_FREE_OFFSETS",{{"SPEED",0}},141)["params"].toObject();auto segments=free["FREE"].toArray();require(segments.size()==2&&segments[0].toObject()["HIGH"].toInt()==895&&segments[1].toObject()["LOW"].toInt()==1105,"Occupied zone ignores observed/requested mode bandwidth");
    auto overlap=occupied;overlap.offsetHz=1100;state.band.push_back(overlap);segments=send("RX.GET_FREE_OFFSETS",{{"SPEED",0}},142)["params"].toObject()["FREE"].toArray();require(segments.size()==2&&segments[1].toObject()["LOW"].toInt()==1205,"Overlapping occupied zones were not merged");
    occupied.lastUtcMs=state.nowMs-30000;state.band={occupied};require(send("RX.GET_FREE_OFFSETS",{},143)["params"].toObject()["FREE"].toArray().size()==1,"A signal aged exactly 30 seconds is still occupied");
    occupied.lastUtcMs=state.nowMs-29999;occupied.speed=Speed::Slow;state.band={occupied};auto older=occupied;older.lastUtcMs--;older.speed=Speed::Turbo;state.band.push_back(older);
    segments=send("RX.GET_FREE_OFFSETS",{{"SPEED",0}},144)["params"].toObject()["FREE"].toArray();require(segments[0].toObject()["HIGH"].toInt()==963&&segments[1].toObject()["LOW"].toInt()==1037,"Latest-per-offset mode or pre-expiry occupancy changed");
    state.band={overlap};overlap.offsetHz=500;state.band.push_back(overlap);segments=send("RX.GET_FREE_OFFSETS",{{"LOW",500},{"HIGH",550},{"SPEED",2}},145)["params"].toObject()["FREE"].toArray();require(segments.empty(),"Too-narrow or blocked segment returned");
    state.band.clear();segments=send("RX.GET_FREE_OFFSETS",{{"LOW",0},{"HIGH",5000},{"SPEED",4}},146)["params"].toObject()["FREE"].toArray();require(segments.size()==1&&segments[0].toObject()["LOW"].toInt()==0&&segments[0].toObject()["HIGH"].toInt()==5000,"Requested passband endpoints changed");
    for(const auto& params:std::vector<QVariantMap>{{{"SPEED",3}},{{"LOW",600},{"HIGH",500}},{{"LOW",-1}},{{"HIGH",5001}},{{"LOW","bad"}},{{"LOW",500},{"HIGH",500}}}){const auto error=send("RX.GET_FREE_OFFSETS",params,147);require(error["type"]=="API.ERROR"&&error["params"].toObject()["_ID"].toInt()==147,"Invalid free-offset request did not return a correlated error");}
    require(!b.available(),"New query/setter acknowledgements leaked to a second client");
    api.station(state);udp::endpoint source;std::array<char,65536> buffer{};until([&]{return peer.available()>0;},"UDP telemetry did not establish its reply endpoint");peer.receive_from(asio::buffer(buffer),source);
    // Drain the TCP station telemetry before checking frame events.
    require(ra.read()["type"]=="STATION.STATUS"&&rb.read()["type"]=="STATION.STATUS","Live station telemetry did not reach both TCP clients");
    const auto query=Message("STATION.GET_GRID","",{{"_ID",303}}).toJson();peer.send_to(asio::buffer(query.constData(),query.size()),source);
    requests.clear();until([&]{requests=api.poll();return !requests.empty();},"UDP request was not received");require(requests.front().client==0,"UDP request acquired a TCP target");api.respond(requests.front(),state);until([&]{return peer.available()>0;},"UDP query response missing");const auto n=peer.receive_from(asio::buffer(buffer),source);const auto grid=QJsonDocument::fromJson(QByteArray(buffer.data(),n)).object();require(grid["value"]=="EM73AA"&&grid["params"].toObject()["_ID"].toInt()==303,"UDP response ID/value changed");
    Activity activity;activity.from="K1ABC";activity.to="N0CALL";activity.command=" SNR?";activity.text="K1ABC: N0CALL SNR?";activity.frameText=activity.text+" ";activity.complete=true;activity.utcMs=activity.lastUtcMs=1700000000000LL;activity.dialHz=14078000;activity.offsetHz=1500;activity.snr=-12;activity.driftSeconds=.2f;api.activity(activity);
    const auto raw=ra.read(),directed=ra.read();require(raw["type"]=="RX.ACTIVITY"&&raw["value"].toString().endsWith(' '),"Raw per-frame text was normalized");require(directed["type"]=="RX.DIRECTED"&&directed["params"].toObject()["FROM"]=="K1ABC"&&directed["params"].toObject()["_ID"].toInt()==-1,"Directed telemetry fields changed");require(rb.read()["type"]=="RX.ACTIVITY"&&rb.read()["type"]=="RX.DIRECTED","Live telemetry was restricted to requesters");
    api.spot(activity);const auto spot=ra.read();require(spot["type"]=="RX.SPOT"&&spot["params"].toObject()["CALL"]=="K1ABC"&&spot["params"].toObject()["FREQ"].toInteger()==14079500,"Spot telemetry fields changed");require(rb.read()["type"]=="RX.SPOT","Spot broadcast was lost");
    auto missing=activity;missing.missingFrame=true;missing.frameText="……";api.activity(missing);
    TransmitEvent tx;tx.state="Transmitting";for(int i=0;i<79;++i)tx.tones[i]=i%8;api.transmit(tx);const auto emitted=ra.read();require(emitted["type"]=="TX.FRAME"&&emitted["params"].toObject()["TONES"].toArray().size()==79,"TX.FRAME is not the 79-tone contract");
    require(rb.read()["type"]=="TX.FRAME","Second client lost TX frame broadcast");
    api.ptt({true,1700000000100LL,false});api.lifecycle({101,true,1700000000101LL});api.lifecycle({101,true,1700000000102LL});api.transmit(tx);api.lifecycle({999,false,1700000000103LL});api.lifecycle({101,false,1700000000200LL});api.lifecycle({101,false,1700000000201LL});api.lifecycle({101,true,1700000000202LL});api.ptt({false,1700000000203LL,true});
    for(auto* reader:{&ra,&rb}){
        const auto on=reader->read(),start=reader->read(),frame=reader->read(),end=reader->read(),off=reader->read();
        require(on["type"]=="RIG.PTT"&&on["params"].toObject()["PTT"].toBool()&&start["type"]=="TX.START"&&frame["type"]=="TX.FRAME"&&end["type"]=="TX.END"&&off["type"]=="RIG.PTT"&&!off["params"].toObject()["PTT"].toBool(),"PTT/START/FRAME/END/OFF ordering or duplicate suppression failed");
        require(start["params"].toObject().size()==2&&start["params"].toObject()["_ID"].toInt()==-1&&start["params"].toObject()["UTC"].toInteger()==1700000000101LL&&end["params"].toObject()["UTC"].toInteger()==1700000000200LL,"TX boundary schema or actual end timestamp changed");
    }
    PendingMessage approval;approval.id=987;approval.text="K1ABC SNR -12";approval.priority=50;approval.offsetHz=1500;approval.approvalDeadlineMs=1700000090000LL;
    api.confirmation({ApprovalResolution::Request,approval,false,1700000000000LL});api.confirmation({ApprovalResolution::Confirmed,approval,true,1700000001000LL});
    api.confirmation({ApprovalResolution::Accepted,approval,true,1700000001000LL});api.confirmation({ApprovalResolution::Expired,approval,false,1700000090000LL});
    for(auto* reader:{&ra,&rb}){const auto request=reader->read(),confirmed=reader->read(),accepted=reader->read(),expired=reader->read();require(request["type"]=="STATION.AUTOREPLY_CONFIRM_REQUEST"&&request["value"]=="K1ABC SNR -12"&&request["params"].toObject()["TIMEOUT"].toInt()==90&&request["params"].toObject()["OFFSET"].toInt()==1500,"Remote confirmation request fields changed");require(confirmed["type"]=="STATION.AUTOREPLY_CONFIRMED"&&confirmed["params"].toObject()["ACCEPTED"].toBool()&&confirmed["params"].toObject()["CONFIRM_ID"].toInt()==987,"Remote confirmation resolution schema changed");require(accepted["type"]=="STATION.AUTOREPLY_CONFIRM_ACCEPTED"&&expired["type"]=="STATION.AUTOREPLY_CONFIRM_EXPIRED"&&expired["params"].toObject()["MESSAGE"]=="K1ABC SNR -12","Local accept/expiry schemas changed");}
    // A client cannot inject server-originated lifecycle or confirmation events.
    for(const auto* type:{"TX.START","TX.END","STATION.AUTOREPLY_CONFIRMED"}){const auto data=Message(type,"",{{"_ID",555}}).toJson()+"\n";asio::write(a,asio::buffer(data.constData(),data.size()));std::vector<ApiRequest> q;until([&]{q=api.poll();return !q.empty();},"Forged event was not routed");api.respond(q.front(),state);}
    std::this_thread::sleep_for(std::chrono::milliseconds(30));require(!a.available()&&!b.available(),"A client forged a server lifecycle event or duplicate boundary leaked");
    cfg.acceptTcp=cfg.acceptUdp=false;api.configure(cfg);tcp::socket observer(io);observer.connect({asio::ip::address_v4::loopback(),tcpPort});const auto ignored=Message("STATION.GET_CALLSIGN","",{{"_ID",400}}).toJson()+"\n";asio::write(observer,asio::buffer(ignored.constData(),ignored.size()));std::this_thread::sleep_for(std::chrono::milliseconds(50));require(api.poll().empty(),"Disabled request gate executed a command");
    std::cout<<"JS8Call TCP/UDP framing, request correlation, telemetry, inbox and request gates: PASS\n";
}
