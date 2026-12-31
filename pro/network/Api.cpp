// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Version.h"
#include "network/Api.h"
#include "core/Frequency.h"
#include "Message.hpp"
#include <QThread>
#include <QSysInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QNetworkDatagram>
#include <QHostInfo>
#include <QTimer>
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <mutex>
#include <set>
#include <algorithm>
namespace js8pro {
namespace {
QString q(const std::string& s){return QString::fromStdString(s);}
std::string s(const QString& s){return s.toStdString();}
QVariantMap frequency(std::int64_t dial,int offset){return {{"FREQ",qlonglong(dial+offset)},{"DIAL",qlonglong(dial)},{"OFFSET",offset}};}

}
bool apiBoolean(const std::string& value){return QVariant(q(value)).toBool();}
class ApiService::Impl {
public:
    QThread thread;QObject* owner=nullptr;QTcpServer* server=nullptr;QUdpSocket* udp=nullptr;QTimer* timer=nullptr;
    struct Client { QTcpSocket* socket;QByteArray input;std::set<std::int64_t> requests; };
    std::map<std::uint64_t,Client> clients;std::uint64_t nextClient=1;
    QHostAddress udpAddress;ApiSettings settings;
    std::int64_t lastDial=0;int lastOffset=0;bool lastPtt=false,rigKnown=false,pttKnown=false;std::uint64_t lifecycleId=0,lastLifecycleId=0;
    mutable std::mutex mutex;std::vector<ApiRequest> requests;std::string state="API disabled";
    Impl(){owner=new QObject;owner->moveToThread(&thread);QObject::connect(&thread,&QThread::finished,owner,&QObject::deleteLater);thread.start();}
    ~Impl(){QMetaObject::invokeMethod(owner,[this]{close();},Qt::BlockingQueuedConnection);thread.quit();thread.wait();}
    void status(std::string value){std::lock_guard lock(mutex);state=std::move(value);}
    void close(){
        if(udp&&!udpAddress.isNull())udp->writeDatagram(Message("CLOSE").toJson(),udpAddress,settings.udpPort);
        for(auto& [id,c]:clients){c.socket->disconnect(owner);delete c.socket;}clients.clear();
        delete server;server=nullptr;delete udp;udp=nullptr;delete timer;timer=nullptr;
        std::lock_guard lock(mutex);requests.clear();
    }
    void send(const Message& message,std::uint64_t target=0,bool broadcast=false){
        const auto data=message.toJson();
        if((broadcast||target==0)&&udp&&!udpAddress.isNull())udp->writeDatagram(data,udpAddress,settings.udpPort);
        for(auto& [id,c]:clients)if((broadcast&&message.id()<0)||(id==target&&c.requests.erase(message.id()))) {
            if(c.socket->bytesToWrite()>1024*1024){auto* socket=c.socket;QMetaObject::invokeMethod(socket,[socket]{socket->abort();});continue;}
            c.socket->write(data);c.socket->write("\n");
        }
    }
    void receive(const QByteArray& line,std::uint64_t client){
        if((client&&!settings.acceptTcp)||(!client&&!settings.acceptUdp))return;
        try {
            auto message=Message::fromJson(line);const auto id=message.ensureId();
            if(message.type()=="PING")return;
            ApiRequest request{id,client,s(message.type()),s(message.value()),{}};
            const auto params=message.params();for(auto i=params.cbegin();i!=params.cend();++i){
                request.params[s(i.key())]=s(i.value().toString());
                if(i.value().metaType().id()==QMetaType::QVariantList){
                    std::vector<std::string> values;bool strings=true;
                    for(const auto& value:i.value().toList()){if(value.metaType().id()!=QMetaType::QString){strings=false;break;}values.push_back(s(value.toString()));}
                    if(strings)request.lists[s(i.key())]=std::move(values);
                }
            }
            if(client){auto& outstanding=clients.at(client).requests;if(outstanding.size()>=1024)outstanding.erase(outstanding.begin());outstanding.insert(id);}
            std::lock_guard lock(mutex);if(requests.size()<256)requests.push_back(std::move(request));
        }catch(const std::exception& e){
            if(client){const auto it=clients.find(client);if(it!=clients.end()){it->second.socket->write(Message("API.ERROR",e.what()).toJson()+"\n");}}
        }
    }
    void configure(ApiSettings cfg){
        close();settings=cfg;rigKnown=false;pttKnown=false;
        if(settings.tcp){
            server=new QTcpServer(owner);
            QObject::connect(server,&QTcpServer::newConnection,owner,[this]{while(server->hasPendingConnections()){
                auto* socket=server->nextPendingConnection();
                if(settings.maxClients&&clients.size()>=static_cast<std::size_t>(settings.maxClients)){socket->write(Message("API.ERROR","Connections Full").toJson()+"\n");socket->disconnectFromHost();socket->deleteLater();continue;}
                const auto id=nextClient++;clients.emplace(id,Client{socket,{},{}});
                QObject::connect(socket,&QTcpSocket::readyRead,owner,[this,id]{
                    auto it=clients.find(id);if(it==clients.end())return;auto& c=it->second;c.input+=c.socket->readAll();
                    if(c.input.size()>1024*1024){c.socket->abort();return;}
                    while(c.input.contains('\n')){const auto n=c.input.indexOf('\n');const auto line=c.input.left(n).trimmed();c.input.remove(0,n+1);if(!line.isEmpty())receive(line,id);}
                });
                QObject::connect(socket,&QTcpSocket::disconnected,owner,[this,id,socket]{clients.erase(id);socket->deleteLater();});
            }});
            if(!server->listen(QHostAddress(q(settings.tcpHost)),settings.tcpPort))status("API TCP: "+s(server->errorString()));else status("API TCP listening");
        }
        if(settings.udp){
            udp=new QUdpSocket(owner);udpAddress=QHostAddress(q(settings.udpHost));
            if(udpAddress.isNull()){const auto addresses=QHostInfo::fromName(q(settings.udpHost)).addresses();if(!addresses.empty())udpAddress=addresses.front();}
            if(udpAddress.isNull()){status("API UDP host could not be resolved");return;}
            udp->bind(udpAddress.protocol()==QAbstractSocket::IPv6Protocol?QHostAddress::AnyIPv6:QHostAddress::AnyIPv4,quint16(0));
            QObject::connect(udp,&QUdpSocket::readyRead,owner,[this]{while(udp->hasPendingDatagrams()){const auto d=udp->receiveDatagram(1024*1024);if(d.senderAddress()==udpAddress&&d.senderPort()==settings.udpPort)receive(d.data(),0);}});
            timer=new QTimer(owner);QObject::connect(timer,&QTimer::timeout,owner,[this]{send(Message("PING","",{{"NAME","JS8call Pro"},{"VERSION",JS8PRO_VERSION},{"UTC",QDateTime::currentMSecsSinceEpoch()}}));});timer->start(15000);
            if(!settings.tcp)status("API UDP enabled");
        }
        if(!settings.tcp&&!settings.udp)status("API disabled");
    }
};
ApiService::ApiService():impl_(std::make_unique<Impl>()){}
ApiService::~ApiService()=default;
void ApiService::configure(const ApiSettings& cfg){if(cfg.tcpPort<1||cfg.tcpPort>65535||cfg.udpPort<1||cfg.udpPort>65535||cfg.maxClients<0||cfg.maxClients>64)throw std::invalid_argument("API ports must be 1–65535; connection limit 0–64.");QMetaObject::invokeMethod(impl_->owner,[this,cfg]{impl_->configure(cfg);},Qt::BlockingQueuedConnection);}
std::vector<ApiRequest> ApiService::poll(){std::lock_guard lock(impl_->mutex);auto r=std::move(impl_->requests);impl_->requests.clear();return r;}
std::string ApiService::status() const{std::lock_guard lock(impl_->mutex);return impl_->state;}
void ApiService::error(const ApiRequest& request,const std::string& error){const Message m("API.ERROR",q(error),{{"_ID",qlonglong(request.id)}});QMetaObject::invokeMethod(impl_->owner,[this,m,target=request.client]{impl_->send(m,target);});}
void ApiService::respond(const ApiRequest& r,const ApiState& state){
    QVariantMap p{{"_ID",qlonglong(r.id)}};QString type,value;
    const auto& settings=state.messaging.settings;
    if(r.type=="STATION.VERSION"){type="STATION.VERSION";p["VERSION"]=JS8PRO_VERSION;}
    else if(r.type=="STATION.GET_OS"){type="STATION.GET_OS";p.insert({{"OS_NAME",QSysInfo::prettyProductName()},{"OS_KERNEL",QSysInfo::kernelType()},{"OS_KERNEL_VERSION",QSysInfo::kernelVersion()}});}
    else if(r.type=="RIG.GET_PTT"){type="RIG.PTT_STATUS";p["PTT"]=state.ptt;p["MESSAGE"]=state.ptt?q(state.transmittingText):QString{};}
    else if(r.type=="TX.GET_QUEUE_DEPTH"){type="TX.QUEUE_DEPTH";p["DEPTH"]=state.queueDepth;}
    else if(r.type=="STATION.SET_MULTI_DECODER"){type=q(r.type);p["MULTI_DECODER"]=state.multiDecoder;p["DEPRECATED"]=true;}
    else if(r.type=="STATION.GET_CONFIG"){
        type="STATION.CONFIG";QVariantList groups;for(const auto& group:settings.groups)groups.append(q(group));
        p.insert({{"AUTO_REPLY",settings.autoReply},{"JS8HB",settings.heartbeatNetworking},{"HBACK",settings.heartbeatAcks},{"HB_INTERVAL",settings.heartbeatMinutes},
          {"HB_TIMER_ACTIVE",settings.heartbeats&&state.messaging.nextHeartbeatMs>0},{"MONITOR",state.monitoring},{"TX_ENABLED",state.armed},{"SPEED",int(state.station.speed)},
          {"CAN_HB",mode(state.station.speed).heartbeat},{"MULTI_DECODER",state.multiDecoder},{"ENHANCED_RX",state.enhancedRx},{"AUTOREPLY_CONFIRMATION",settings.confirmation},{"MY_GROUPS",groups},{"AVOID_ALLCALL",settings.avoidAllcall}});
    }
    else if(r.type=="STATION.SET_AUTO_REPLY"){type=q(r.type);p["AUTO_REPLY"]=settings.autoReply;}
    else if(r.type=="STATION.SET_JS8HB"){type=q(r.type);p["JS8HB"]=settings.heartbeatNetworking;}
    else if(r.type=="STATION.SET_HBACK"){type=q(r.type);p["HBACK"]=settings.heartbeatAcks;}
    else if(r.type=="STATION.SET_HB_INTERVAL"){type=q(r.type);p["HB_INTERVAL"]=settings.heartbeatMinutes;}
    else if(r.type=="STATION.SET_HB_TIMER"){type=q(r.type);p["HB_TIMER_ACTIVE"]=settings.heartbeats&&state.messaging.nextHeartbeatMs>0;}
    else if(r.type=="STATION.SET_AUTOREPLY_CONFIRMATION"){type="STATION.AUTOREPLY_CONFIRMATION";p["AUTOREPLY_CONFIRMATION"]=settings.confirmation;}
    else if(r.type=="STATION.SET_AVOID_ALLCALL"){type=q(r.type);p["AVOID_ALLCALL"]=settings.avoidAllcall;}
    else if(r.type=="STATION.SET_GROUPS"){type=q(r.type);QVariantList groups;for(const auto& group:settings.groups)groups.append(q(group));p["GROUPS"]=groups;}
    else if(r.type=="RX.GET_FILTER"||r.type=="RX.SET_FILTER"){type="RX.FILTER";p.insert({{"CENTER",state.filterCenterHz},{"WIDTH",state.station.filterWidthHz},{"ENABLED",state.station.filterEnabled}});}
    else if(r.type=="RX.SET_FILTER_ENABLED"){type=q(r.type);p["ENABLED"]=state.station.filterEnabled;}
    else if(r.type=="RX.GET_FREE_OFFSETS"){
        // Match the improved fork's mode-aware occupied intervals, latest per offset,
        // 30-second aging and minimum returned segment width (networkMessage.cpp).
        const auto integer=[&](const std::string& key,int fallback){if(!r.params.contains(key))return fallback;bool ok=false;const auto value=q(r.field(key)).toInt(&ok);if(!ok)throw std::invalid_argument("Invalid numeric "+key);return value;};
        int speed,low,high;try{speed=integer("SPEED",int(state.station.speed));low=integer("LOW",500);high=integer("HIGH",2500);
          if(std::none_of(modes.begin(),modes.end(),[&](const auto& m){return int(m.speed)==speed;}))throw std::invalid_argument("Unsupported JS8 speed.");
          if(low<0||high>5000||low>=high)throw std::invalid_argument("Offset range must satisfy 0 <= LOW < HIGH <= 5000 Hz.");
        }catch(const std::exception& e){error(r,e.what());return;}
        const int bw=mode(static_cast<Speed>(speed)).bandwidthHz;const auto now=state.nowMs?state.nowMs:QDateTime::currentMSecsSinceEpoch();
        std::map<int,Activity> latest;for(const auto& activity:state.band){auto it=latest.find(activity.offsetHz);if(it==latest.end()||it->second.lastUtcMs<=activity.lastUtcMs)latest[activity.offsetHz]=activity;}
        std::vector<std::pair<int,int>> occupied;for(const auto& [offset,a]:latest){if(now-a.lastUtcMs>=30000)continue;const int half=bw/2+mode(a.speed).bandwidthHz/2;occupied.emplace_back(offset-half,offset+half);}
        std::sort(occupied.begin(),occupied.end());QVariantList free;int cursor=low;
        const auto gap=[&](int end){if(end-cursor>=bw)free.append(QVariantMap{{"LOW",cursor},{"HIGH",end},{"WIDTH",end-cursor}});};
        for(const auto& [begin,end]:occupied){if(end<=cursor)continue;if(begin>cursor)gap(std::min(begin,high));cursor=std::max(cursor,end);if(cursor>=high)break;}
        if(cursor<high)gap(high);
        type="RX.FREE_OFFSETS";p.insert({{"FREE",free},{"SPEED",speed},{"BANDWIDTH",bw},{"LOW",low},{"HIGH",high}});
    }
    else if(r.type=="STATION.DESELECT"||r.type=="STATION.CLEAR_TEXT"||r.type=="STATION.SEND_HB"){type=q(r.type);}
    else if(r.type=="STATION.GET_SPOT"||r.type=="STATION.SET_SPOT"){type="STATION.SPOT";p["value"]=state.spot;}
    else if(r.type=="RIG.SET_TUNE"){type="RIG.SET_TUNE";p["value"]=state.tuning;if(!state.commandError.empty())p["ERROR"]=q(state.commandError);}
    else if(r.type=="RIG.TX_HALT"){type="RIG.TX_HALT";p["value"]=state.armed;}
    else if(r.type=="RIG.GET_FREQ"){type="RIG.FREQ";p.insert(frequency(state.station.requestedDialHz,state.station.offsetHz));}
    else if(r.type=="STATION.GET_CALLSIGN"){type="STATION.CALLSIGN";value=q(state.station.settings.callsign);}
    else if(r.type=="STATION.GET_GRID"||r.type=="STATION.SET_GRID"){type="STATION.GRID";value=q(state.station.settings.grid);}
    else if(r.type=="STATION.GET_INFO"||r.type=="STATION.SET_INFO"){type="STATION.INFO";value=q(state.station.settings.info);}
    else if(r.type=="STATION.GET_STATUS"||r.type=="STATION.SET_STATUS"){type="STATION.STATUS";value=q(state.station.settings.status);}
    else if(r.type=="MODE.GET_SPEED"||r.type=="MODE.SET_SPEED"){type=r.type=="MODE.SET_SPEED"&&!state.commandError.empty()?"MODE.SET_SPEED":"MODE.SPEED";p["SPEED"]=int(state.station.speed);}
    else if(r.type=="RX.GET_CALL_SELECTED"){type="RX.CALL_SELECTED";value=q(state.selected);}
    else if(r.type=="RX.GET_TEXT"){type="RX.TEXT";value=q(state.rxText).right(1024);}
    else if(r.type=="TX.GET_TEXT"||r.type=="TX.SET_TEXT"){type="TX.TEXT";value=q(state.station.draft).right(1024);}
    else if(r.type=="RX.GET_CALL_ACTIVITY") {type="RX.CALL_ACTIVITY";for(const auto& a:state.calls)p[q(a.from)]=QVariantMap{{"SNR",a.snr},{"GRID",q(a.grid)},{"UTC",qlonglong(a.lastUtcMs)}};}
    else if(r.type=="RX.GET_BAND_ACTIVITY") {
        type="RX.BAND_ACTIVITY";std::map<int,Activity> latest;
        for(const auto& a:state.band){const auto i=latest.find(a.offsetHz);if(i==latest.end()||i->second.lastUtcMs<=a.lastUtcMs)latest[a.offsetHz]=a;}
        for(const auto& [offset,a]:latest){auto d=frequency(a.dialHz,a.offsetHz);d.insert({{"TEXT",q(a.frameText)},{"SNR",a.snr},{"UTC",qlonglong(a.lastUtcMs)}});p[QString::number(offset)]=d;}
    }
    else if(r.type=="INBOX.GET_MESSAGES"&&state.store){
        type="INBOX.MESSAGES";QVariantList messages;const auto filter=r.field("CALLSIGN");
        auto pattern=QRegularExpression::escape(q(filter));pattern.replace('%',".*");pattern.replace('_',".");const QRegularExpression match("^"+pattern+"$",QRegularExpression::CaseInsensitiveOption);
        auto items=state.store->inbox();std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){return a.utcMs>b.utcMs;});std::map<std::string,int> count;
        for(const auto& i:items){if(i.type!="STORE"&&i.type!="READ"&&i.type!="UNREAD")continue;if(count[i.type]>=1000)continue;if(!filter.empty()&&!match.match(q(i.type=="STORE"?i.to:i.from)).hasMatch())continue;const auto json=state.store->messageJson(i.id);if(!json.empty()){messages.append(Message::fromJson(QByteArray::fromStdString(json)).toVariantMap());++count[i.type];}}
        p["MESSAGES"]=messages;
    }
    else if(r.type=="INBOX.STORE_MESSAGE"&&state.store){if(r.field("CALLSIGN").empty()||r.field("TEXT").empty())return;InboxItem i;i.type="STORE";i.from=state.station.settings.callsign;i.path=i.from;i.to=r.field("CALLSIGN");i.text=r.field("TEXT");i.utcMs=QDateTime::currentMSecsSinceEpoch();i.command=" MSG ";i.speed=state.station.speed;type="INBOX.MESSAGE";p["ID"]=qlonglong(state.store->put(i));}
    else {QMetaObject::invokeMethod(impl_->owner,[this,r]{if(const auto it=impl_->clients.find(r.client);it!=impl_->clients.end())it->second.requests.erase(r.id);});return;} // Successful setters/send/raise are deliberately silent upstream.
    if(!state.commandError.empty())p["ERROR"]=q(state.commandError);
    const Message message(type,value,p);QMetaObject::invokeMethod(impl_->owner,[this,message,target=r.client]{impl_->send(message,target);});
}
void ApiService::activity(const Activity& a,const std::string& eot){
    if(a.missingFrame)return; // Local expiry is not a decoded radio frame.
    auto p=frequency(a.dialHz,a.offsetHz);p.insert({{"_ID",-1},{"SNR",a.snr},{"SPEED",int(a.speed)},{"TDRIFT",a.driftSeconds},{"UTC",qlonglong(a.lastUtcMs)}});
    const Message raw("RX.ACTIVITY",q(a.frameText),p);
    QMetaObject::invokeMethod(impl_->owner,[this,raw]{impl_->send(raw,0,true);});
    if(!a.complete||!a.checksumValid||!a.sequenceValid||a.command.empty())return;
    const auto text=q(wireText(a.text))+" "+q(eot)+" ";p.insert({{"FROM",q(a.from)},{"TO",q(a.to)},{"CMD",q(a.command)},{"GRID",q(a.grid)},{"EXTRA",q(a.extra)},{"TEXT",text},{"UTC",qlonglong(a.utcMs)}});
    const Message directed("RX.DIRECTED",text,p);QMetaObject::invokeMethod(impl_->owner,[this,directed]{impl_->send(directed,0,true);});
}
void ApiService::spot(const Activity& a){auto p=frequency(a.dialHz,a.offsetHz);p.insert({{"_ID",-1},{"CALL",q(a.from)},{"SNR",a.snr},{"GRID",q(a.grid)}});const Message m("RX.SPOT","",p);QMetaObject::invokeMethod(impl_->owner,[this,m]{impl_->send(m,0,true);});}
void ApiService::rig(std::int64_t dial,int offset,bool ptt,std::int64_t utc,bool publishPtt){
    auto p=frequency(dial,offset);p["_ID"]=-1;p["BAND"]=q(bandForFrequency(dial));const Message f("RIG.FREQ","",p),t("RIG.PTT",ptt?"on":"off",{{"_ID",-1},{"PTT",ptt},{"UTC",qlonglong(utc)}});
    QMetaObject::invokeMethod(impl_->owner,[this,f,t,dial,offset,ptt,publishPtt]{if(!impl_->rigKnown||dial!=impl_->lastDial||offset!=impl_->lastOffset)impl_->send(f,0,true);if(publishPtt){if(!impl_->pttKnown||ptt!=impl_->lastPtt)impl_->send(t,0,true);impl_->lastPtt=ptt;impl_->pttKnown=true;}impl_->lastDial=dial;impl_->lastOffset=offset;impl_->rigKnown=true;});
}
void ApiService::ptt(const PttEvent& e){const Message m("RIG.PTT",e.on?"on":"off",{{"_ID",-1},{"PTT",e.on},{"UTC",qlonglong(e.utcMs)}});QMetaObject::invokeMethod(impl_->owner,[this,m,e]{if(e.force||!impl_->pttKnown||e.on!=impl_->lastPtt)impl_->send(m,0,true);impl_->lastPtt=e.on;impl_->pttKnown=true;});}
void ApiService::lifecycle(const TransmitLifecycleEvent& e){if(!e.id)return;const Message m(e.start?"TX.START":"TX.END","",{{"_ID",-1},{"UTC",qlonglong(e.utcMs)}});QMetaObject::invokeMethod(impl_->owner,[this,m,e]{if(e.start){if(impl_->lifecycleId||e.id<=impl_->lastLifecycleId)return;impl_->lifecycleId=e.id;impl_->lastLifecycleId=e.id;}else{if(impl_->lifecycleId!=e.id)return;impl_->lifecycleId=0;}impl_->send(m,0,true);});}
void ApiService::confirmation(const ApprovalEvent& e){const auto& p=e.request;QVariantMap params{{"_ID",-1},{"CONFIRM_ID",qulonglong(p.id)}};QString type,value;
    switch(e.resolution){
      case ApprovalResolution::Request:type="STATION.AUTOREPLY_CONFIRM_REQUEST";value=q(p.text);params.insert({{"PRIORITY",p.priority},{"OFFSET",p.offsetHz},{"TIMEOUT",qlonglong(std::max<std::int64_t>(0,(p.approvalDeadlineMs-e.utcMs+999)/1000))}});break;
      case ApprovalResolution::Accepted:type="STATION.AUTOREPLY_CONFIRM_ACCEPTED";value=q(p.text);params.insert({{"PRIORITY",p.priority},{"OFFSET",p.offsetHz}});break;
      case ApprovalResolution::Expired:type="STATION.AUTOREPLY_CONFIRM_EXPIRED";params["MESSAGE"]=q(p.text);break;
      case ApprovalResolution::Confirmed:type="STATION.AUTOREPLY_CONFIRMED";params.insert({{"ACCEPTED",e.accepted},{"MESSAGE",q(p.text)}});break;
    }const Message message(type,value,params);QMetaObject::invokeMethod(impl_->owner,[this,message]{impl_->send(message,0,true);});
}
void ApiService::transmit(const TransmitEvent& tx){if(tx.state!="Transmitting")return;QVariantList tones;for(const auto tone:tx.tones)tones.append(tone);const Message m("TX.FRAME","",{{"_ID",-1},{"TONES",tones}});QMetaObject::invokeMethod(impl_->owner,[this,m]{impl_->send(m,0,true);});}
void ApiService::station(const ApiState& state){auto p=frequency(state.station.requestedDialHz,state.station.offsetHz);p.insert({{"_ID",-1},{"SPEED",int(state.station.speed)},{"SELECTED",q(state.selected)}});const Message m("STATION.STATUS","",p);QMetaObject::invokeMethod(impl_->owner,[this,m]{impl_->send(m,0,true);});}
void ApiService::logged(const QsoEntry& e,const std::string& adif){const Message m("LOG.QSO",q(adif),{{"_ID",-1},{"UTC.ON",qlonglong(e.onMs)},{"UTC.OFF",qlonglong(e.offMs)},{"CALL",q(e.call)},{"GRID",q(e.grid)},{"FREQ",qlonglong(e.frequencyHz)},{"MODE","MFSK"},{"SUBMODE","JS8"},{"RPT.SENT",q(e.sent)},{"RPT.RECV",q(e.received)},{"NAME",q(e.name)},{"COMMENTS",q(e.comments)},{"STATION.OP",q(e.operatorCall)},{"STATION.CALL",q(e.stationCall)},{"STATION.GRID",q(e.stationGrid)},{"EXTRA",QVariantMap{}}});QMetaObject::invokeMethod(impl_->owner,[this,m]{impl_->send(m,0,true);});}
}
