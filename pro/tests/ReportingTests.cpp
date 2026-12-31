// SPDX-License-Identifier: GPL-3.0-or-later
#include "reporting/Reporting.h"
#include "reporting/upstream/SpotClient.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <boost/asio.hpp>
#include <iostream>
#include <thread>
#include <mutex>
#include <algorithm>
namespace asio=boost::asio;using udp=asio::ip::udp;using tcp=asio::ip::tcp;using namespace js8pro;
static_assert(QT_VERSION_MAJOR==6);
void require(bool b,const char* why){if(!b){std::cerr<<why<<'\n';std::exit(1);}}
template<class F>void until(F f,const char* why){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(6);bool ready=false;while(!(ready=f())&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(20));require(ready,why);}
std::vector<std::string> drain(udp::socket& socket){std::vector<std::string> out;while(socket.available()){std::array<char,65536>b;udp::endpoint sender;const auto n=socket.receive_from(asio::buffer(b),sender);out.emplace_back(b.data(),n);}return out;}
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);
    QPointer<SpotClient> clientLifetime;QPointer<QObject> implementationLifetime;
    {
        QObject owner;
        clientLifetime=new SpotClient("127.0.0.1",0,"offline-lifetime-check",&owner);
        require(clientLifetime->children().size()==1,"SpotClient implementation was not constructed");
        implementationLifetime=clientLifetime->children().front();
        // Do not start the client: this lifetime check performs no networking.
    }
    require(clientLifetime.isNull()&&implementationLifetime.isNull(),"SpotClient owner destruction did not release the client and implementation");
    asio::io_context io;udp::socket psk(io,{asio::ip::address_v4::loopback(),0}),spot(io,{asio::ip::address_v4::loopback(),0}),n1mm(io,{asio::ip::address_v4::loopback(),0});
    tcp::acceptor n3server(io,{asio::ip::address_v4::loopback(),0});std::mutex mutex;std::string logged;
    std::jthread n3([&]{tcp::socket client(io);n3server.accept(client);std::array<char,8192>b;boost::system::error_code error;while(!error){const auto n=client.read_some(asio::buffer(b),error);if(n){std::lock_guard lock(mutex);logged.append(b.data(),n);}}});
    ReportingService service;ReportingSettings cfg;cfg.enabled=cfg.psk=cfg.js8=true;cfg.aprs=false;cfg.pskHost=cfg.js8Host="127.0.0.1";cfg.pskPort=psk.local_endpoint().port();cfg.js8Port=spot.local_endpoint().port();cfg.n1mm=cfg.n3fjp=true;cfg.n1mmPort=n1mm.local_endpoint().port();cfg.n3fjpPort=n3server.local_endpoint().port();cfg.block={"W9XYZ"};service.configure(cfg,{"K1ABC","EM73","DIPOLE","READY"});
    Activity a;a.from="N0CALL";a.grid="FN31";a.dialHz=14078000;a.offsetHz=1500;a.snr=-12;a.complete=true;a.utcMs=a.lastUtcMs=1700000000000LL;
    service.receive(a);std::vector<std::string> pskPackets,spots;
    until([&]{service.flush();auto p=drain(psk);pskPackets.insert(pskPackets.end(),p.begin(),p.end());p=drain(spot);spots.insert(spots.end(),p.begin(),p.end());return !pskPackets.empty()&&spots.size()>=2;},"Upstream reporting encoders did not reach loopback sinks");
    bool remote=false;for(const auto& p:pskPackets){require(p.size()>=16&&p[0]==0&&p[1]==10,"PSK report is not IPFIX version 10");require((static_cast<unsigned char>(p[2])*256+static_cast<unsigned char>(p[3]))==p.size(),"PSK IPFIX length mismatch");remote|=p.find("N0CALL")!=std::string::npos;}require(remote,"PSK report omitted remote station");
    bool local=false,rx=false;for(const auto& p:spots){const auto o=QJsonDocument::fromJson(QByteArray::fromStdString(p)).object();local|=o["type"]=="RX.LOCAL";rx|=o["type"]=="RX.SPOT"&&o["params"].toObject()["CALLSIGN"]=="N0CALL";}require(local&&rx,"JS8 spot protocol omitted local/remote station");
    a.from="W9XYZ";service.receive(a);a.from="K2REP";a.replay=true;service.receive(a);std::this_thread::sleep_for(std::chrono::milliseconds(100));service.flush();std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for(const auto& p:drain(spot))require(p.find("W9XYZ")==std::string::npos&&p.find("K2REP")==std::string::npos,"Replay/blacklist was reported");
    service.pollSpots();service.dialChanged(7078000,Speed::Turbo);a.from="K2TEST";a.replay=false;a.dialHz=7078000;service.receive(a);std::this_thread::sleep_for(std::chrono::milliseconds(150));require(service.pollSpots().empty(),"Spot escaped the band-change settling delay");bool settled=false;until([&]{const auto events=service.pollSpots();settled|=std::any_of(events.begin(),events.end(),[](const auto& item){return item.from=="K2TEST";});return settled;},"Queued spot did not resume after band settling");
    QsoEntry q;q.call="N0CALL";q.grid="FN31";q.stationCall="K1ABC";q.stationGrid="EM73";q.frequencyHz=14079500;q.onMs=q.offMs=1700000000000LL;q.name="A&B";q.comments="TEST";q.sent=q.received="-12";service.logged(q);until([&]{return n1mm.available()>0;},"N1MM ADIF datagram missing");require(drain(n1mm).front()==MessageStore::adif(q),"N1MM ADIF content changed");
    until([&]{std::lock_guard lock(mutex);return logged.find("CHECKLOG")!=std::string::npos;},"N3FJP log/check command missing");{std::lock_guard lock(mutex);require(logged.find("<fldCall>N0CALL</fldCall>")!=std::string::npos&&logged.find("A&amp;B")!=std::string::npos,"N3FJP fields/XML escaping failed");}
    const auto vector=gridVector("EM73","FN31");require(!vector.distance.empty()&&!vector.bearing.empty(),"Original geodesic telemetry was unavailable");
    std::cout<<"Upstream PSK/JS8 spot wire formats, replay/blacklist suppression, N1MM/N3FJP and geodesic telemetry: PASS\n";
}
