// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Messaging.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLocale>
#include <QProcess>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace js8pro;
namespace {
void require(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
std::string bytes(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
QString q(const std::string& s){return QString::fromStdString(s);}
std::string str(const QJsonValue& v){return v.toString().toStdString();}
struct Temp {std::filesystem::path path=std::filesystem::temp_directory_path()/("pro-rx-log-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));~Temp(){std::filesystem::remove_all(path);}};
struct Reference {
    QProcess process;
    explicit Reference(const QString& path){process.start(path,{});require(process.waitForStarted(),"Reference formatter did not start");}
    ~Reference(){process.closeWriteChannel();process.waitForFinished(30000);}
    QJsonObject ask(const JS8::Event::Decoded& f,std::int64_t now,const MessagingContext& c,const DirectedLog& d={},const char* locale="C",std::int64_t previous=0){
        QJsonObject input{{"action","receive-log"},{"locale",locale},{"now",qlonglong(now+c.station.driftMs)},{"dial",qlonglong(c.station.requestedDialHz)},{"selectedOffset",c.station.offsetHz},{"utc",f.utc},{"snr",f.snr},{"dt",f.xdt},{"offset",f.frequency},{"packed",q(f.data)},{"bits",f.type},{"quality",f.quality},{"mode",f.mode},{"from",q(d.from)},{"to",q(d.to)},{"command",q(d.command)},{"extra",q(d.extra)},{"text",q(d.text)},{"last",bool(d.bits&2)},{"eot",q(c.eot)},{"commandSnr",d.snr}};
        input["observed"]=qlonglong(now);input["previousObserved"]=qlonglong(previous);
        const auto line=QJsonDocument(input).toJson(QJsonDocument::Compact)+'\n';require(process.write(line)==line.size(),"Reference input write failed");process.waitForBytesWritten();
        while(!process.canReadLine())require(process.waitForReadyRead(30000),"Reference formatter response missing");
        const auto output=QJsonDocument::fromJson(process.readLine());require(output.isObject(),"Reference returned invalid JSON");return output.object();
    }
};
MessagingContext context(){MessagingContext c;c.station.settings={"N0CALL","EM73AA","DIPOLE","READY"};c.station.offsetHz=1937;return c;}
JS8::Event::Decoded event(const WireFrame& f,Speed speed,int index=0){return {123400+index,-7-index,.2f+index*.1f,1500.75f,f.packed,f.bits,1.f,int(speed)};}
const auto start=*parseUtc("2026-12-31 12:34:56");
void frameFormat(Reference& ref){
    Temp temp;MessagingService service(91);service.open(temp.path.string());auto c=context();std::string expected;int index=0;
    for(const auto& m:modes){
        const auto frames=encodeMessage({"K1ABC","FN31",{},{}},"N0CALL MSG HELLO WORLD FROM CAMP WITH  TWO SPACES",m.speed);
        require(frames.size()>2,"Fixture did not produce partial frames");
        for(const auto& wire:frames){auto f=event(wire,m.speed,index++);const auto now=start+index*60000;const auto original=ref.ask(f,now,c);
            if(expected.empty())expected+=str(original["header"]);expected+=str(original["frame"]);
            service.receiveFrame(f,c,now);require(bytes(temp.path/"ALL.TXT")==expected,"ALL.TXT frame bytes differ from original DecodedText/writeAllTxt");
            auto duplicate=f;duplicate.type^=1;duplicate.frequency=3100;
            const auto boundary=m.speed==Speed::Normal?8000:m.periodSeconds*500;
            require(ref.ask(duplicate,now+boundary-1,c,{},"C",now)["duplicate"].toBool(),"Original duplicate-window fixture changed");
            service.receiveFrame(duplicate,c,now+boundary-1);require(bytes(temp.path/"ALL.TXT")==expected,"Log dedupe incorrectly depends on bits or frequency");
            const auto later=now+boundary;require(!ref.ask(f,later,c,{},"C",now)["duplicate"].toBool(),"Original duplicate boundary fixture changed");
            service.receiveFrame(f,c,later);expected+=str(ref.ask(f,later,c)["frame"]);
            require(bytes(temp.path/"ALL.TXT")==expected,"Half-period duplicate boundary differs from upstream");
        }
    }
    auto f=JS8::Event::Decoded{235959,-33,-1.25f,701.9f,"NOT A FRAME!",3,.1f,0};c.station.driftMs=2500;
    const auto midnight=*parseUtc("2026-12-31 23:59:59");auto original=ref.ask(f,midnight,c);service.receiveFrame(f,c,midnight);
    expected+=str(original["header"])+str(original["frame"]);require(bytes(temp.path/"ALL.TXT")==expected,"Midnight/drift header or unknown low-confidence frame differs from upstream");
    MessageEngine parser;require(!parser.accept(f,midnight),"Unknown-frame fixture unexpectedly parsed");
    c.station.requestedDialHz=7078000;f.data=encodeMessage({"K1ABC","FN31",{},{}},"N0CALL SNR?",Speed::Normal).front().packed;
    service.receiveFrame(f,c,midnight+60000);expected+=str(ref.ask(f,midnight+60000,c)["frame"]);require(bytes(temp.path/"ALL.TXT")==expected,"Retune invented an extra receive header");
    service.store()->clearLog(false);service.receiveFrame(f,c,midnight+120000);original=ref.ask(f,midnight+120000,c);
    require(bytes(temp.path/"ALL.TXT")==str(original["header"])+str(original["frame"]),"Erase ALL.TXT did not restore its upstream header");
    require(!std::filesystem::exists(temp.path/"DIRECTED.TXT"),"Raw frames produced assembled directed records");
}
void directedFormat(Reference& ref){
    struct Case {std::string from,message,to,command,extra,text;};
    const std::vector<Case> cases{
        {"K1ABC","N0CALL SNR?","N0CALL"," SNR?",{},{}},
        {"K1ABC","N0CALL SNR -12","N0CALL"," SNR","-12",{}},
        {"K1ABC","N0CALL INFO?","N0CALL"," INFO?",{},{}},
        {"K1ABC","N0CALL MSG HELLO WORLD FROM CAMP WITH  TWO SPACES","N0CALL"," MSG",{},"HELLO WORLD FROM CAMP WITH  TWO SPACES"},
        {"K1ABC/P","N0CALL MSG HELLO WORLD FROM CAMP","N0CALL"," MSG",{},"HELLO WORLD FROM CAMP"},
        {"K1ABC","N0CALL/P MSG HELLO WORLD FROM CAMP","N0CALL/P"," MSG",{},"HELLO WORLD FROM CAMP"},
        {"K1ABC","CQ CQ CQ FN31","@ALLCALL"," CQ",{},{}},
        {"K1ABC","HEARTBEAT FN31","@HB"," HEARTBEAT",{},{}},
        {"K1ABC","N0CALL SNR? HELLO WORLD","N0CALL"," SNR?",{},"HELLO WORLD"}};
    for(const auto& m:modes)for(const auto& fixture:cases){
        Temp temp;MessagingService service(92);service.open(temp.path.string());auto c=context();c.eot="✓";c.station.driftMs=-1750;
        MessageEngine parser;const auto frames=encodeMessage({fixture.from,"FN31",{},{}},fixture.message,m.speed);
        std::string expected;int records=0,headerSnr=0;bool foundHeader=false,buffered=false;std::string cqText;
        for(std::size_t i=0;i<frames.size();++i){auto f=event(frames[i],m.speed,int(i));const auto now=start+std::int64_t(i)*m.periodSeconds*1000;const auto decoded=ref.ask(f,now,c);
            if(decoded["heartbeat"].toBool()||decoded["parts"].toArray().size()>=3){headerSnr=f.snr;foundHeader=true;buffered=decoded["buffered"].toBool();if(fixture.command==" CQ")cqText=str(decoded["message"]);}
            service.receiveFrame(f,c,now);auto a=parser.accept(f,now);require(a.has_value(),"Valid directed fixture failed assembly");
            if(a->directedLog){
                require(foundHeader,"Directed record appeared before original header");const auto& record=*a->directedLog;
                require(record.from==fixture.from&&record.to==fixture.to&&record.command==fixture.command,"Directed log identity/command metadata differs from fixture");
                if(record.extra!=fixture.extra||record.text!=(fixture.command==" CQ"?cqText:fixture.text))std::cerr<<"Fixture "<<fixture.message<<" mode="<<int(m.speed)<<" extra=["<<record.extra<<"] text=["<<record.text<<"]\n";
                require(record.extra==fixture.extra&&record.text==(fixture.command==" CQ"?cqText:fixture.text),"Directed payload/extras differ from original command construction");
                require(record.snr==headerSnr,"Buffered log used final data-frame SNR instead of command-header SNR");
                DirectedLog known{fixture.from,fixture.to,fixture.command,fixture.extra,fixture.command==" CQ"?cqText:fixture.text,headerSnr,record.bits};
                if(buffered)require(record.bits&2,"Buffered command logged before completion");
                expected+=str(ref.ask(f,now,c,known)["directed"]);++records;
            }
            service.receiveDirectedLog(*a,c,now);service.receive(*a,c,now);
            require(bytes(temp.path/"DIRECTED.TXT")==expected,"DIRECTED.TXT bytes differ from original writeMsgTxt");
        }
        require(records==1,"Directed command omitted or logged more than once");
    }
    // Locale applies to MHz in DIRECTED.TXT, not the raw frame spacing/DT fields.
    Temp temp;MessagingService service(93);service.open(temp.path.string());auto c=context();auto f=event(encodeMessage({"K1ABC","FN31",{},{}},"N0CALL SNR?",Speed::Normal).front(),Speed::Normal);
    DirectedLog record{"K1ABC","N0CALL"," SNR?",{},{},50,3};Activity a;a.directedLog=record;
    QLocale::setDefault(QLocale("de_DE"));service.receiveDirectedLog(a,c,start);
    require(bytes(temp.path/"DIRECTED.TXT")==str(ref.ask(f,start,c,record,"de_DE")["directed"]),"Directed locale or clamped/signed SNR differs from upstream");QLocale::setDefault(QLocale::c());
    record.command=" INFO";record.text="VALUE WITH  TWO SPACES \t\n\xc2\xa0";a.directedLog=record;
    const auto previous=bytes(temp.path/"DIRECTED.TXT");service.receiveDirectedLog(a,c,start+1000);
    require(bytes(temp.path/"DIRECTED.TXT")==previous+str(ref.ask(f,start+1000,c,record)["directed"]),"Directed whitespace or Unicode end trimming differs from upstream");
}
void gates(Reference& ref){
    Temp temp;MessagingService service(94);service.open(temp.path.string());auto c=context();auto settings=service.settings();settings.writeLogs=false;service.configure(settings,start);
    const auto frames=encodeMessage({"K1ABC","FN31",{},{}},"N0CALL MSG HELLO WORLD FROM CAMP",Speed::Normal);auto f=event(frames.front(),Speed::Normal);
    Activity suppressed;suppressed.directedLog=DirectedLog{"K1ABC","N0CALL"," SNR?",{},{},-12,3};service.receiveDirectedLog(suppressed,c,start);
    require(!std::filesystem::exists(temp.path/"DIRECTED.TXT"),"Disabled logging appended a directed record");
    service.receiveFrame(f,c,start);settings.writeLogs=true;service.configure(settings,start);service.receiveFrame(f,c,start+1);
    require(!std::filesystem::exists(temp.path/"ALL.TXT"),"Enabling logs reprinted a suppressed duplicate");
    service.receiveFrame(f,c,start+20000,true);auto replay=c;replay.replay=true;service.receiveFrame(f,replay,start+20000);
    require(!std::filesystem::exists(temp.path/"ALL.TXT"),"Replay appended raw receive log or polluted live cache");
    service.receiveFrame(f,c,start+20000);auto original=ref.ask(f,start+20000,c);require(bytes(temp.path/"ALL.TXT")==str(original["header"])+str(original["frame"]),"Live logging failed after disabled/replay input");
    // Corrupt the final CRC-bearing data while retaining a valid data frame.
    auto broken=frames;broken.back().packed=encodeMessage({"K1ABC","FN31",{},{}},"BAD",Speed::Normal,{},false,true).back().packed;
    std::string rawExpected=bytes(temp.path/"ALL.TXT");MessageEngine parser;int records=0;for(std::size_t i=0;i<broken.size();++i){auto d=event(broken[i],Speed::Normal,int(i));const auto t=start+60000+int(i)*15000;
        rawExpected+=str(ref.ask(d,t,c)["frame"]);
        service.receiveFrame(d,c,t);if(auto a=parser.accept(d,t)){records+=a->directedLog.has_value();service.receiveDirectedLog(*a,c,t);service.receive(*a,c,t);}}
    require(bytes(temp.path/"ALL.TXT")==rawExpected,"Bad-checksum raw frames were dropped or replaced with assembled text");
    require(records==0&&!std::filesystem::exists(temp.path/"DIRECTED.TXT"),"Bad-checksum message entered directed log");
    require(service.store()->unreadCount()==0,"Bad-checksum message reached inbox");
    // A failed log destination must not be a dependency of policy/inbox work.
    Temp failed;MessagingService recover(95);recover.open(failed.path.string());std::filesystem::create_directory(failed.path/"ALL.TXT");std::filesystem::create_directory(failed.path/"DIRECTED.TXT");
    MessageEngine assembly;int failures=0;for(std::size_t i=0;i<frames.size();++i){auto d=event(frames[i],Speed::Normal,int(i));const auto t=start+int(i)*15000;
        try{recover.receiveFrame(d,c,t);}catch(const std::exception&){++failures;}
        if(auto a=assembly.accept(d,t)){try{recover.receiveDirectedLog(*a,c,t);}catch(const std::exception&){++failures;}recover.receive(*a,c,t);}}
    require(failures>1&&recover.store()->unreadCount()==1,"Log write failure blocked compatible message/inbox processing");
    std::filesystem::remove_all(failed.path/"ALL.TXT");std::filesystem::remove_all(failed.path/"DIRECTED.TXT");
    recover.receiveFrame(f,c,start+300000);require(std::filesystem::exists(failed.path/"ALL.TXT"),"Raw log did not recover after destination repair");
    Activity a;a.directedLog=DirectedLog{"K1ABC","N0CALL"," SNR?",{},{},-12,3};a.replay=true;recover.receiveDirectedLog(a,c,start);
    require(!std::filesystem::exists(failed.path/"DIRECTED.TXT"),"Replay appended directed log");
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);require(argc==3,"Need reference formatter and case");QLocale::setDefault(QLocale::c());Reference ref(QString::fromLocal8Bit(argv[1]));const std::string which=argv[2];
    if(which=="frame-format")frameFormat(ref);else if(which=="directed-format")directedFormat(ref);else if(which=="gates-recovery")gates(ref);else require(false,"Unknown case");std::cout<<which<<": PASS\n";
}
