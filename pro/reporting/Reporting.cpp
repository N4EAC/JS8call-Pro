// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/Version.h"
#include "reporting/Reporting.h"
#include "reporting/PskConfiguration.h"
#include "upstream/PSKReporter.hpp"
#include "upstream/SpotClient.h"
#include "upstream/APRSISClient.h"
#include "core/upstream/Geodesic.hpp"
#include "messaging/Store.h"
#include <QThread>
#include <QCoreApplication>
#include <deque>
#include <QTimer>
#include <QDateTime>
#include <QTimeZone>
#include <QUdpSocket>
#include <QTcpSocket>
#include <QRegularExpression>
#include <mutex>
#include <map>
#include <algorithm>
namespace js8pro {
namespace {QString q(const std::string& s){return QString::fromStdString(s);}}
GridVector gridVector(const std::string& from,const std::string& to,bool miles){const auto a=q(from),b=q(to);const auto v=Geodesic::vector(a,b);return {v.distance().toString(miles,true).toStdString(),v.azimuth().toString(true).toStdString()};}
class ReportingService::Impl {
public:
    QThread thread;QObject* owner;PSKReporter* psk=nullptr;SpotClient* js8=nullptr;APRSISClient* aprs=nullptr;Configuration config;
    ReportingSettings prefs;StationSettings station;std::map<std::string,std::int64_t> seen;
    std::int64_t dial=0,settleUntil=0;std::deque<Activity> pending;std::vector<Activity> spotEvents;
    mutable std::mutex mutex;std::string state="Reporting disabled";
    Impl(){owner=new QObject;owner->moveToThread(&thread);QObject::connect(&thread,&QThread::finished,owner,&QObject::deleteLater);thread.start();QMetaObject::invokeMethod(owner,[this]{auto* timer=new QTimer(owner);QObject::connect(timer,&QTimer::timeout,owner,[this]{drainPending();});timer->start(250);});}
    ~Impl(){QMetaObject::invokeMethod(owner,[this]{clear();},Qt::BlockingQueuedConnection);thread.quit();thread.wait();}
    void status(std::string value){std::lock_guard lock(mutex);state=std::move(value);}
    void clear(){delete psk;psk=nullptr;delete js8;js8=nullptr;delete aprs;aprs=nullptr;seen.clear();pending.clear();{std::lock_guard lock(mutex);spotEvents.clear();}}
    void setup(const ReportingSettings& p,const StationSettings& s){
        clear();prefs=p;station=s;
        if(!p.enabled||!validCallsign(s.callsign)){status("Reporting disabled");return;}
        const auto executable=QCoreApplication::applicationDirPath();config.data=QDir(executable+"/../Resources");if(!config.data.exists("eclipse.txt"))config.data=QDir(executable+"/assets");
        config.tcp=p.pskTcp;config.host=q(p.pskHost);config.port=p.pskPort;
        if(p.psk){psk=new PSKReporter(&config,"JS8call Pro " JS8PRO_VERSION);QObject::connect(psk,&PSKReporter::errorOccurred,owner,[this](const QString& error){status("PSK: "+error.toStdString());});psk->start();psk->setLocalStation(q(s.callsign),q(s.grid),q(s.info));}
        if(p.js8){js8=new SpotClient(q(p.js8Host),p.js8Port,"JS8call Pro " JS8PRO_VERSION);QObject::connect(js8,&SpotClient::error,owner,[this](const QString& error){status("JS8 spots: "+error.toStdString());});js8->start();js8->setLocalStation(q(s.callsign),q(s.grid),q(s.info));}
        if(p.aprs){aprs=new APRSISClient(q(p.aprsHost),p.aprsPort);aprs->setPaused(false);aprs->setSkipPercent(.25f);aprs->setLocalStation("APJ8CL",QString::number(APRSISClient::hashCallsign("APJ8CL")));}
        status("Reporting enabled");
    }
    void drainPending(){if(QDateTime::currentMSecsSinceEpoch()<settleUntil)return;while(!pending.empty()){auto a=std::move(pending.front());pending.pop_front();if(!dial||a.dialHz==dial)receive(a);}}
    void receive(const Activity& a){
        if(!prefs.enabled||a.replay||!a.complete||!a.checksumValid||!a.sequenceValid||!validCallsign(a.from)||baseCall(a.from)==baseCall(station.callsign))return;
        if(std::find(prefs.block.begin(),prefs.block.end(),a.from)!=prefs.block.end()||std::find(prefs.block.begin(),prefs.block.end(),baseCall(a.from))!=prefs.block.end())return;
        const auto now=QDateTime::currentMSecsSinceEpoch();
        if(now<settleUntil){if(pending.size()<256)pending.push_back(a);return;}
        if(dial&&a.dialHz!=dial)return;
        {std::lock_guard lock(mutex);if(spotEvents.size()<256)spotEvents.push_back(a);}
        const auto key=a.from+"|"+std::to_string(a.dialHz)+"|"+a.grid;
        const auto old=seen.find(key);const bool fresh=old==seen.end()||old->second+300000<=now;
        if(fresh){
            seen[key]=now;std::erase_if(seen,[now](const auto& entry){return entry.second+3600000<now;});
            if(psk&&!a.grid.empty())psk->addRemoteStation(q(a.from),q(a.grid),a.dialHz+a.offsetHz,"JS8",a.snr);
            if(js8)js8->enqueueSpot(q(a.from),q(a.grid),int(a.speed),a.dialHz,a.offsetHz,a.snr);
        }
        if(js8&&a.to.starts_with('@'))js8->enqueueCmd(q(a.command).trimmed(),q(a.from),q(a.to),"",q(a.payload),q(a.grid),q(a.extra),int(a.speed),a.dialHz,a.offsetHz,a.snr);
        if(aprs&&a.to=="@APRSIS"){
            const auto by=APRSISClient::replaceCallsignSuffixWithSSID(q(station.callsign),q(baseCall(station.callsign)));
            const auto from=APRSISClient::replaceCallsignSuffixWithSSID(q(a.from),q(baseCall(a.from)));
            if(a.command==" GRID"&&a.grid.size()>=4)aprs->enqueueSpot(by,from,q(a.grid),QString::number((a.dialHz+a.offsetHz)/1e6,'f',6)+"MHz "+QString::number(a.snr)+"dB");
            else if(a.command==" CMD")aprs->enqueueThirdParty(by,from,q(a.payload));
        }
    }
};
ReportingService::ReportingService():impl_(std::make_unique<Impl>()){}
ReportingService::~ReportingService()=default;
void ReportingService::configure(const ReportingSettings& p,const StationSettings& s){for(const int port:{p.pskPort,p.js8Port,p.aprsPort,p.n1mmPort,p.n3fjpPort})if(port<1||port>65535)throw std::invalid_argument("Reporting ports must be 1–65535.");QMetaObject::invokeMethod(impl_->owner,[this,p,s]{impl_->setup(p,s);},Qt::BlockingQueuedConnection);}
void ReportingService::receive(const Activity& a){QMetaObject::invokeMethod(impl_->owner,[this,a]{impl_->receive(a);});}
void ReportingService::dialChanged(std::int64_t dial,Speed speed){QMetaObject::invokeMethod(impl_->owner,[this,dial,speed]{if(impl_->dial==dial)return;impl_->dial=dial;impl_->settleUntil=QDateTime::currentMSecsSinceEpoch()+mode(speed).periodSeconds*800;impl_->pending.clear();});}
std::vector<Activity> ReportingService::pollSpots(){std::lock_guard lock(impl_->mutex);std::vector<Activity> events;events.swap(impl_->spotEvents);return events;}
void ReportingService::flush(){QMetaObject::invokeMethod(impl_->owner,[this]{impl_->drainPending();if(impl_->psk)impl_->psk->sendReport(true);if(impl_->js8)impl_->js8->flush();if(impl_->aprs)impl_->aprs->sendReports();});}
std::string ReportingService::status() const{std::lock_guard lock(impl_->mutex);return impl_->state;}
void ReportingService::logged(const QsoEntry& e){QMetaObject::invokeMethod(impl_->owner,[this,e]{
    const auto& p=impl_->prefs;const auto adif=QByteArray::fromStdString(MessageStore::adif(e));
    if(p.n1mm){QUdpSocket socket;if(socket.writeDatagram(adif,QHostAddress(q(p.n1mmHost)),p.n1mmPort)<0)impl_->status("N1MM: "+socket.errorString().toStdString());}
    if(p.n3fjp){
        const auto date=QDateTime::fromMSecsSinceEpoch(e.onMs,QTimeZone("UTC"));
        const auto band=QRegularExpression("<band:[0-9]+>([^ <]+)").match(QString::fromUtf8(adif)).captured(1).remove('m');
        QString data="<CMD><ADDDIRECT><EXCLUDEDUPES>TRUE</EXCLUDEDUPES><STAYOPEN>FALSE</STAYOPEN>";
        const auto field=[&](const char* tag,const QString& value){const auto t=QString::fromLatin1(tag);data+="<"+t+">"+value.toHtmlEscaped()+"</"+t+">";};
        field("fldDateStr",date.toString("yyyy/MM/dd"));field("fldTimeOnStr",date.toString("H:mm"));field("fldCall",q(e.call));field("fldGridR",q(e.grid));field("fldBand",band);field("fldFrequency",QString::number(e.frequencyHz/1e6,'f',6));field("fldMode","JS8");field("fldOperator",q(e.operatorCall));field("fldNameR",q(e.name));field("fldComments",q(e.comments));field("fldRstS",q(e.sent));field("fldRstR",q(e.received));data+="</CMD>\r\n<CMD><CHECKLOG></CMD>\r\n";
        QTcpSocket socket;socket.connectToHost(q(p.n3fjpHost),p.n3fjpPort);if(socket.waitForConnected(500)){socket.write(data.toUtf8());if(!socket.waitForBytesWritten(500))impl_->status("N3FJP: "+socket.errorString().toStdString());socket.disconnectFromHost();}else impl_->status("N3FJP: "+socket.errorString().toStdString());
    }
});}
}
