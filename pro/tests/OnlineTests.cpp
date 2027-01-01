// SPDX-License-Identifier: GPL-3.0-or-later
#include "services/Online.h"
#include "core/UserProfiles.h"
#include "core/PackedSpectrum.h"
#include "core/Appearance.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>
#include <iostream>
#include <fstream>
using namespace js8pro;
namespace {void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}template<class F>void rejects(F fn,const char* why){bool rejected=false;try{fn();}catch(...){rejected=true;}require(rejected,why);}void write(const QString& p,const QByteArray& data){QFile f(p);require(f.open(QIODevice::WriteOnly),"fixture write failed");f.write(data);}void run(const QString& exe,const QStringList& args){QProcess p;p.start(exe,args);require(p.waitForFinished(15000)&&p.exitCode()==0,"fixture process failed");}
QByteArray releases(QString tag,QString digest="sha256:"+QString(64,'a')){return QJsonDocument(QJsonArray{QJsonObject{{"tag_name",tag},{"draft",false},{"html_url","https://github.com/N4EAC/JS8call-Pro/releases/tag/"+tag},{"assets",QJsonArray{QJsonObject{{"name","JS8call-Pro-macOS-arm64.zip"},{"browser_download_url","https://github.com/N4EAC/JS8call-Pro/releases/download/"+tag+"/app.zip"},{"size",100},{"digest",digest}}}}}}).toJson();}
void http(){
    QTcpServer server;require(server.listen(QHostAddress::LocalHost),"loopback server failed");
    QByteArray seen,response="HTTP/1.1 200 OK\r\nContent-Length: 11\r\nConnection: close\r\n\r\n{\"ok\":true}";
    QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{auto* socket=server.nextPendingConnection();QObject::connect(socket,&QTcpSocket::readyRead,socket,[&,socket]{seen+=socket->readAll();if(!seen.contains("\r\n\r\n"))return;socket->write(response);socket->disconnectFromHost();});});
    const auto url=QUrl("http://127.0.0.1:"+QString::number(server.serverPort())+"/transport");
    require(webRequest(url,"{\"x\":1}","test-secret")=="{\"ok\":true}"&&seen.contains("POST /transport")&&seen.contains("Authorization: Bearer test-secret"),"JSON HTTP transport failed");
    seen.clear();rejects([&]{webRequest(url,{}, {},4);},"response limit ignored");
    const auto errorText=[&]{try{webRequest(url);}catch(const std::exception& e){return std::string(e.what());}return std::string{};};
    seen.clear();response="HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    require(errorText().find("HTTP 503")!=std::string::npos,"HTTP failure lost useful status");
    seen.clear();response="HTTP/1.1 403 Forbidden\r\nX-RateLimit-Remaining: 0\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    require(errorText().find("request limit reached")!=std::string::npos,"rate limit misreported as credentials or connectivity failure");
    rejects([]{webRequest(QUrl("http://example.org"));},"plaintext remote request accepted");
}

void issueDrafts(){
    const auto title=QString::fromUtf8("Audio + meter & title=override # é");
    const auto detail=QString::fromUtf8("First line + 50% &body=wrong\n第二行 🚀\n[repro](https://example.org?a=1&b=2)");
    const auto report=issueDraft(" Test User ","test+pro@example.org",title,detail,true);
    const QUrlQuery query(report.url);
    require(!report.pasteBody&&report.url.scheme()=="https"&&report.url.host()=="github.com"&&report.url.path()=="/N4EAC/JS8call-Pro/issues/new"&&report.url.userInfo().isEmpty()&&report.url.fragment().isEmpty(),"report destination or normal prefill incorrect");
    require(query.queryItems().size()==2&&query.queryItemValue("title",QUrl::FullyDecoded)==title&&query.queryItemValue("body",QUrl::FullyDecoded)==report.body,"report URL changed Unicode, newlines or reserved characters");
    require(report.url.toEncoded().contains("%2B")&&report.body.contains(detail)&&report.body.contains("Reporter: Test User\nEmail: test+pro@example.org\nBuild:"),"report disclosure/body lost");
    const auto longText=QString(40000,QChar(0x03bb));const auto large=issueDraft("Test","test@example.org","Long report",longText,true);
    require(large.pasteBody&&large.body.endsWith(longText)&&large.url.toEncoded().size()<=6000&&!QUrlQuery(large.url).hasQueryItem("body")&&QUrlQuery(large.url).queryItemValue("title")=="Long report","long report truncated or URL overflowed");
    rejects([]{issueDraft("Test","test@example.org","Title","Details",false);},"public report prepared without consent");
    rejects([]{issueDraft("Test","invalid","Title","Details",true);},"invalid email accepted");
    rejects([]{issueDraft("Test","test@example.org"," ","Details",true);},"empty title accepted");
    rejects([]{issueDraft("Test","test@example.org","Title",QString(40001,'x'),true);},"over-limit report accepted");
}
void updater(){require(compatibleSystem("27.3","27.3.1")&&!compatibleSystem("28.0","27.3")&&!compatibleSystem("","27.3"),"minimum OS gating failed");require(newerRelease(releases("v0.21.5-beta.1.10"),"v0.21.5-beta.1.7").has_value(),"beta revision sorted lexically");require(!newerRelease(releases("v0.21.5-beta.1.5"),"v0.21.5-beta.1.7"),"updater downgrades installed build");require(!newerRelease(releases("v0.21.5-beta.1.8",""),"v0.21.5-beta.1.7"),"updater accepts missing SHA256 digest");require(newerRelease(releases("v0.22.0"),"v0.21.5-beta.1.99").has_value(),"stable update lost");
#ifdef __APPLE__
    QTemporaryDir temp;const auto root=temp.path()+"/quoted ' path";QDir().mkpath(root);const auto target=root+"/Pro.app",source=root+"/new.app",backup=root+"/previous.app",ack=root+"/ack",launcher=root+"/launch",script=root+"/apply.sh";QDir().mkpath(target);QDir().mkpath(source);write(target+"/identity","old");write(source+"/identity","new");write(launcher,"#!/bin/sh\nwhile [ $# -gt 0 ]; do if [ \"$1\" = --update-ack ]; then shift; /usr/bin/touch \"$1\"; break; fi; shift; done\n");QFile::setPermissions(launcher,QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner);write(script,updateScript(source,target,backup,ack,999999,{},launcher,2).toUtf8());run("/bin/sh",{script});QFile identity(target+"/identity");require(identity.open(QIODevice::ReadOnly),"identity read failed");require(identity.readAll()=="new"&&!QFileInfo::exists(backup),"successful update retained old bundle or failed replacement");identity.close();QFile::remove(ack);QDir().mkpath(source);write(source+"/identity","broken");write(launcher,"#!/bin/sh\nexit 0\n");write(script,updateScript(source,target,backup,ack,999999,{},launcher,2).toUtf8());QProcess rollback;rollback.start("/bin/sh",{script});require(rollback.waitForFinished(5000)&&rollback.exitCode()==1,"failed startup did not rollback");require(identity.open(QIODevice::ReadOnly),"identity read failed");require(identity.readAll()=="new"&&!QFileInfo::exists(backup),"rollback did not restore working app");
    // A real ZIP extraction exercises libarchive's path and symlink defenses.
    QDir().mkpath(root+"/archive/JS8call Pro.app/Contents");write(root+"/archive/JS8call Pro.app/Contents/file","payload");run("/usr/bin/ditto",{"--norsrc","--noextattr","-c","-k","--keepParent",root+"/archive/JS8call Pro.app",root+"/good.zip"});extractUpdate(root+"/good.zip",root+"/unpack");require(QFileInfo::exists(root+"/unpack/JS8call Pro.app/Contents/file"),"valid archive not extracted");
    std::filesystem::create_symlink("../../../../outside",(root+"/archive/JS8call Pro.app/escape").toStdString());run("/usr/bin/ditto",{"--norsrc","--noextattr","-c","-k","--keepParent",root+"/archive/JS8call Pro.app",root+"/bad.zip"});rejects([&]{extractUpdate(root+"/bad.zip",root+"/reject");},"outside symlink accepted");
#endif
}
void weather(){const auto l=weatherLocation("em73");require(std::abs(l.latitude-33.5)<1e-9&&std::abs(l.longitude+85)<1e-9,"Maidenhead location incorrect");require(weatherLocation("EM73AA00").latitude>33&&weatherLocation("-30,120").longitude==120,"coordinate/grid parsing failed");rejects([]{weatherLocation("ZZ99");},"invalid location accepted");QJsonObject daily{{"time",QJsonArray{"2027-01-01"}},{"temperature_2m_max",QJsonArray{12.0}},{"temperature_2m_min",QJsonArray{2.0}},{"precipitation_sum",QJsonArray{1.5}},{"wind_speed_10m_max",QJsonArray{25.0}},{"wind_direction_10m_dominant",QJsonArray{270.0}}};QJsonObject root{{"daily",daily},{"daily_units",QJsonObject{{"temperature_2m_max",QString::fromUtf8("°C")},{"precipitation_sum","mm"},{"wind_speed_10m_max","km/h"}}}};auto bytes=QJsonDocument(root).toJson();require(weatherBulletin(bytes,l,0)=="WX EM73 2027-01-01 UTC HI 12C LO 2C RAIN 1.5MM WIND 25KM/H FROM 270DEG SRC OPEN-METEO","weather bulletin/units drifted");require(weatherBulletin(bytes,l,0,true).startsWith("WIND EM73"),"WIND bulletin failed");rejects([&]{weatherBulletin(bytes,l,5);},"missing forecast day fabricated");daily.remove("temperature_2m_min");root["daily"]=daily;rejects([&]{weatherBulletin(QJsonDocument(root).toJson(),l,0);},"partial weather fabricated");}
void profiles(){QTemporaryDir temp;const auto root=std::filesystem::path(temp.path().toStdString());auto a=userRadioPath(root,{"Alice","Radio A"}),b=userRadioPath(root,{"Bob","Radio A"});std::filesystem::create_directories(a);std::filesystem::create_directories(b);std::ofstream(a/"settings.ini")<<"Alice";std::ofstream(b/"settings.ini")<<"Bob";require(a!=b&&userRadioProfiles(root).size()==5,"user/radio isolation failed");rejects([&]{userRadioPath(root,{"../Alice","Radio"});},"profile traversal accepted");Profiles configs(a.string());configs.clone({},"Portable");require(std::filesystem::exists(configs.path("Portable"))&&!std::filesystem::exists(b/"configurations"/"Portable.ini"),"configuration crossed users");}
void display(){SpectrumFrame f;f.binHz=1;for(int i=0;i<2048;++i)f.db.push_back(-150.f+i*.071234f);PackedSpectrum p(f);require(p.db.size()*sizeof(p.db[0])==f.db.size()*sizeof(f.db[0])/2,"history memory not halved");for(int i=0;i<2046;++i)require(std::abs(p.sample(i+.25f)-std::lerp(f.db[i],f.db[i+1],.25f))<.0051f,"history interpolation lost calibration");for(const auto theme:{UiTheme::Light,UiTheme::Dark,UiTheme::Gray}){const auto& c=palette(theme);require(contrast(c.text,c.field)>=4.5&&contrast(c.text,c.surface)>=4.5&&contrast(c.secondary,c.surface)>=4.5,"theme text contrast failed");}require(parseTheme("GRAY")==UiTheme::Gray&&std::string(themeName(UiTheme::Gray))=="GRAY","GRAY roundtrip failed");}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{if(argc==3&&std::string(argv[1])=="--validate-bundle"){validateUpdateBundle(QString::fromUtf8(argv[2]));std::cout<<"Bundle identity, architecture, signature and macOS compatibility PASS\n";return 0;}http();issueDrafts();updater();weather();profiles();display();issueBody("Test User","test@example.org","Test","Details");rejects([]{issueBody("","bad","","");},"incomplete issue accepted");std::cout<<"Offline HTTP, report, updates/rollback, weather, profiles, display PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
