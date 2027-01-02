// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/MapLayers.h"
#include "services/MapTiles.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QFile>
#include <QTimer>
#include <QDateTime>
#include <memory>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace js8pro;
void check(bool v,const char* text){if(!v)throw std::runtime_error(text);}
void geometry(){
    for(const auto grid:{"EM73","FN31PR","QF56AA12"}){auto p=gridLocation(grid);check(p&&mapLocator(*p,std::string(grid).size()/2)==grid,"grid layer labels disagree with locator coordinates");}
    check(mapLocator({180,90},2)=="AR09","grid pole/dateline bounds wrong");
    check(visibleStreetTiles({0,0,360},1000,600).empty(),"world overview requested street tiles");
    for(auto view:{MapView{-85,33,.005},MapView{179.99,0,.01},MapView{-179.99,-80,1}}){const auto tiles=visibleStreetTiles(view,1000,600);check(!tiles.empty()&&tiles.size()<=48,"visible tile queue unbounded/empty");for(const auto& t:tiles){check(t.z>=6&&t.z<=19&&t.x>=0&&t.x<(1<<t.z)&&t.y>=0&&t.y<(1<<t.z)&&t.north>t.south&&t.east>t.west,"tile indices/wrap/geography invalid");check(std::abs(mapMercator(t.north)*(1<<t.z)-t.y)<.0001,"Mercator tile latitude inconsistent");}}
    check(visibleStreetTiles({0,0,.001},1400,600)[0].z==19,"street-level zoom capped too early");
    StationMap m;check(m.streets&&!m.gridLayer&&!m.timezones,"map layer defaults changed");
}
void http(const QString& fixture){
    QFile file(fixture);check(file.open(QIODevice::ReadOnly),"tile fixture missing");auto png=file.readAll();check(mapTilePng(png)&&!mapTilePng("not a PNG"),"PNG validation failed");auto bomb=png;bomb[16]=127;check(!mapTilePng(bomb),"oversized image dimensions accepted");
    QTemporaryDir cache;QTcpServer server;check(server.listen(QHostAddress::LocalHost),"loopback tile server unavailable");QByteArray seen;int requests=0;bool malformed=false;
    QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{auto* socket=server.nextPendingConnection();auto data=std::make_shared<QByteArray>();QObject::connect(socket,&QTcpSocket::readyRead,socket,[&,socket,data]{*data+=socket->readAll();if(!data->contains("\r\n\r\n"))return;seen=*data;++requests;auto body=malformed?QByteArray("bad"):png;socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nCache-Control: public, max-age=604800\r\nDate: "+QDateTime::currentDateTimeUtc().toString("ddd, dd MMM yyyy HH:mm:ss 'GMT'").toLatin1()+"\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);socket->disconnectFromHost();});});
    const auto url=QUrl("http://127.0.0.1:"+QString::number(server.serverPort())+"/14/321/654.png");check(fetchMapTile(url,cache.path(),true)==png,"tile download changed PNG");check(seen.contains("User-Agent: JS8call-Pro/")&&seen.contains("Accept: image/png")&&!seen.toLower().contains("referer:")&&!seen.contains("no-cache"),"tile service headers violate provider policy");check(fetchMapTile(url,cache.path(),true)==png&&requests==1,"fresh tiles were downloaded again instead of cached");
    discardMapTile(url,cache.path());check(fetchMapTile(url,cache.path(),true)==png&&requests==2,"discarded invalid-cache tile was not downloaded again");
    malformed=true;bool rejected=false;try{fetchMapTile(QUrl(url.toString()+"?bad=1"),cache.path(),true);}catch(...){rejected=true;}check(rejected,"malformed tile response accepted");rejected=false;try{fetchMapTile(url,cache.path(),false);}catch(...){rejected=true;}check(rejected,"production HTTP tile URL accepted");
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{check(argc>=2,"need case");if(std::string(argv[1])=="geometry")geometry();else if(argc==3)http(argv[2]);else throw std::runtime_error("unknown case");std::cout<<"Map layers: PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
