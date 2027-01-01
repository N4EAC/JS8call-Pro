// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/CallMetadata.h"
#include "core/ActivityView.h"
#include "session/Session.h"
#include "logbook/adif.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>
#include <QTemporaryDir>
#include <QDir>
#include <iostream>
#include <stdexcept>
using namespace js8pro;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F fn,const char* message){bool failed=false;try{fn();}catch(...){failed=true;}check(failed,message);}
std::string date(const QsoEntry& q){return q.onMs>0?QDateTime::fromMSecsSinceEpoch(q.onMs,QTimeZone("UTC")).toString("yyyyMMdd").toStdString():std::string{};}
QsoEntry entry(std::string call,std::int64_t time,std::string grid={},std::string name={},std::string comment={}){QsoEntry q;q.call=call;q.onMs=q.offMs=time;q.frequencyHz=14078000;q.grid=grid;q.name=name;q.comments=comment;return q;}
// Actual upstream ADIF storage plus the field-by-field LogBook::findCallDetails
// algorithm (logbook/logbook.cpp). This oracle does not use Pro's reverse scan.
LoggedCall reference(const ADIF& log,const std::string& call){LoggedCall detail;for(const auto& q:log.find(QString::fromStdString(call))){if(detail.grid.empty()&&!q.grid.isEmpty())detail.grid=q.grid.toStdString();if(detail.date.empty()&&!q.date.isEmpty())detail.date=q.date.toStdString();if(detail.name.empty()&&!q.name.isEmpty())detail.name=q.name.toStdString();if(detail.comments.empty()&&!q.comment.isEmpty())detail.comments=q.comment.toStdString();}return detail;}
void compare(const std::vector<QsoEntry>& entries){
    ADIF original;for(const auto& q:entries)original.add(QString::fromStdString(q.call),"20m","MFSK","JS8",QString::fromStdString(q.grid),QString::fromStdString(date(q)),QString::fromStdString(q.name),QString::fromStdString(q.comments));
    const auto history=loggedCalls(entries);for(const auto& [call,actual]:history){const auto expected=reference(original,call);check(actual.grid==expected.grid&&actual.date==expected.date&&actual.name==expected.name&&actual.comments==expected.comments,"metadata differs from compiled upstream ADIF oracle");}
}
void history(){
    std::vector<QsoEntry> rows{entry("K1ABC",1800000000000LL,"FN31PR","Older name","Older comment"),entry("K1ABC/P",1700000000000LL,"QF56AA","Portable","Portable comment"),entry("K1ABC",1600000000000LL,"","Newer inserted name",""),entry("K1ABC",0," EM73AA ","","Newest inserted comment")};
    compare(rows);const auto index=loggedCalls(rows);const auto& d=index.at("K1ABC");check(d.name=="Newer inserted name"&&d.comments=="Newest inserted comment"&&d.grid==" EM73AA "&&d.date==date(rows[2]),"fields/date were chosen by QSO time instead of insertion order");
    auto value=callMetadata("K1ABC","",index,{});check(value.worked&&value.grid=="EM73AA"&&value.name==d.name,"logged grid not trimmed/resolved");
    check(callMetadata("K1ABC","  IO91WM ",index,{}).grid=="IO91WM","history replaced a live grid");
    check(!callMetadata("K1ABC/M","",index,{}).worked&&callMetadata("K1ABC/P","",index,{}).name=="Portable","portable callsigns were merged by base call");
    const std::map<std::string,Contact> contacts{{"K1ABC",{"K1ABC","","Explicit comment"}}};value=callMetadata("K1ABC","",index,contacts);check(value.name.empty()&&value.comments=="Explicit comment"&&value.worked,"explicit blank contact override lost");
    rows[0].name="Edited old name";compare(rows);check(loggedCalls(rows).at("K1ABC").name=="Newer inserted name","editing an older QSO changed its insertion precedence");rows[2].name.clear();compare(rows);check(loggedCalls(rows).at("K1ABC").name=="Edited old name","empty new fields did not fall back independently");
    QTemporaryDir temp;MessageStore store(temp.path().toStdString());for(auto q:rows)if(q.onMs>0)store.logQso(q);ADIF reloaded;reloaded.init(temp.path()+"/js8call_log.adi");reloaded.load();const auto stored=loggedCalls(store.qsos());for(const auto& [call,d]:stored){const auto original=reference(reloaded,call);check(d.name==original.name&&d.grid==original.grid&&d.comments==original.comments&&d.date==original.date,"SQLite/export/reload order differs from original ADIF");}
}
void revisions(){
    MessageStore store;check(store.metadataRevision()==0,"metadata revision did not start at zero");auto q=entry("K1ABC",1700000000000LL,"FN31PR","Alice","Old");auto revision=store.metadataRevision();q.id=store.logQso(q);check(store.metadataRevision()>revision,"new log record did not invalidate metadata");revision=store.metadataRevision();q.name="Edited";store.logQso(q);check(store.metadataRevision()>revision&&store.qsos().size()==1&&loggedCalls(store.qsos()).at(q.call).name=="Edited","QSO edit duplicated a record or failed to invalidate metadata");
    revision=store.metadataRevision();store.contact({q.call,"","Blank override"});check(store.metadataRevision()>revision,"contact upsert did not invalidate metadata");revision=store.metadataRevision();store.eraseContact(q.call);check(store.metadataRevision()>revision,"contact erase did not invalidate metadata");revision=store.metadataRevision();store.eraseContact(q.call);check(store.metadataRevision()==revision,"missing contact erase invalidated metadata");
    auto next=entry("K2ABC",1600000000000LL,"EM73","Bob");check(store.importQsos({next})==1&&store.metadataRevision()>revision,"committed QSO import did not invalidate metadata");revision=store.metadataRevision();check(store.importQsos({next})==0&&store.metadataRevision()==revision,"duplicate import invalidated metadata");
    auto bad=next;bad.call="K3ABC";auto invalid=next;invalid.onMs=0;rejects([&]{store.importQsos({bad,invalid});},"invalid import did not roll back");check(store.qsos().size()==2&&store.metadataRevision()==revision,"rolled-back import changed metadata revision");rejects([&]{store.logQso(invalid);},"invalid QSO accepted");check(store.metadataRevision()==revision,"rejected QSO changed revision");
    store.state("test","value");store.save({0,"Test","Text"});InboxItem item;item.from="K9ABC";item.to="N0CALL";item.text="UNREAD";const auto id=store.put(item);store.setType(id,"READ");store.erase(id);store.clearLog(false);check(store.metadataRevision()==revision,"unrelated state/inbox/saved/receive-log edits invalidate logbook metadata");store.clearLog(true);check(store.metadataRevision()>revision&&store.qsos().empty(),"clear QSO log did not invalidate metadata");
    QTemporaryDir temp;MessageStore exportFailure(temp.path().toStdString());check(QDir().mkdir(temp.path()+"/js8call_log.adi"),"cannot prepare export failure");rejects([&]{exportFailure.logQso(next);},"export failure fixture unexpectedly succeeded");check(exportFailure.metadataRevision()>0&&exportFailure.qsos().size()==1,"committed database edit lost invalidation when export failed");
}
void manual(){
    const auto a=manualStationActivity("K1ABC/P");check(a.from=="K1ABC/P"&&!a.utcMs&&!a.lastUtcMs&&!a.dialHz&&!a.offsetHz&&!a.snr&&!a.driftSeconds&&a.speed==Speed::Normal&&!a.complete&&!a.ackUtc&&!a.cqUtc&&a.grid.empty(),"manual station fabricated telemetry instead of upstream value initialization");
    const auto now=QDateTime::currentMSecsSinceEpoch();const QDateTime unknown;check(unknown.secsTo(QDateTime::currentDateTimeUtc())==0,"upstream invalid-time oracle changed");check(activityFresh(a,1,now)&&activityFresh(a,1,now+86400000)&&activityAge(0,now)=="now","manual station aging/age differs from upstream invalid QDateTime");
    SessionData session;session.calls={a};const auto restored=decodeSession(encodeSession(session)).calls.at(0);check(!activityTimestamp(restored)&&!restored.offsetHz&&!restored.dialHz&&activityFresh(restored,1,now),"session reload fabricated manual telemetry");
    auto received=a;received.utcMs=received.lastUtcMs=now;received.offsetHz=1725;received.snr=-18;received.speed=Speed::Slow;check(!activityFresh(received,1,now+120000)&&activityAge(received.lastUtcMs,now+120000)=="2m","real received telemetry no longer ages");
}
}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{const std::string part=argc>1?argv[1]:"all";if(part=="history"||part=="all")history();if(part=="revisions"||part=="all")revisions();if(part=="manual"||part=="all")manual();std::cout<<"Call metadata "<<part<<": PASS\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
