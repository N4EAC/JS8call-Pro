// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Store.h"
#include "Message.hpp"
#include <QDateTime>
#include <QTimeZone>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QTextStream>
#include <QSaveFile>
#include <QJsonArray>
#include <sqlite3.h>
#include <algorithm>
#include <cctype>
#include <mutex>
#include <stdexcept>
#include <tuple>
#include <set>
#include <sstream>
namespace js8pro {
namespace {
QString q(const std::string& s) { return QString::fromUtf8(s.data(),s.size()); }
std::string s(const QString& v) { return v.toUtf8().toStdString(); }
std::string utc(std::int64_t ms,const char* format="yyyy-MM-dd HH:mm:ss") { return s(QDateTime::fromMSecsSinceEpoch(ms,QTimeZone("UTC")).toString(format)); }
struct Query {
    sqlite3_stmt* stmt=nullptr; sqlite3* db;
    Query(sqlite3* d,const char* sql):db(d) { if(sqlite3_prepare_v2(d,sql,-1,&stmt,nullptr)!=SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(d)); }
    ~Query() { sqlite3_finalize(stmt); }
    void text(int i,const std::string& v) { if(sqlite3_bind_text(stmt,i,v.data(),v.size(),SQLITE_TRANSIENT)!=SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db)); }
    void integer(int i,std::int64_t v) { if(sqlite3_bind_int64(stmt,i,v)!=SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db)); }
    bool row() { const auto rc=sqlite3_step(stmt); if(rc==SQLITE_ROW)return true;if(rc!=SQLITE_DONE)throw std::runtime_error(sqlite3_errmsg(db));return false; }
    std::string value(int i) const { const auto* text=sqlite3_column_text(stmt,i);return text ? std::string(reinterpret_cast<const char*>(text),sqlite3_column_bytes(stmt,i)) : ""; }
    std::int64_t number(int i) const { return sqlite3_column_int64(stmt,i); }
};
std::string encode(const InboxItem& item) {
    QVariantMap params{{"UTC",q(utc(item.utcMs))},{"UTC_MS",static_cast<qlonglong>(item.utcMs)},
        {"FROM",q(item.from)},{"TO",q(item.to)},{"TEXT",q(item.text)},{"PATH",q(item.path)},
        {"GRID",q(item.grid)},{"CMD",q(item.command)},{"SNR",item.snr},{"OFFSET",item.offsetHz},{"TDRIFT",item.driftSeconds},
        {"DIAL",static_cast<qlonglong>(item.dialHz)},{"FREQ",static_cast<qlonglong>(item.dialHz+item.offsetHz)},{"SUBMODE",static_cast<int>(item.speed)}};
    return Message(q(item.type),"",params).toJson().toStdString();
}
InboxItem decode(std::int64_t id,const std::string& bytes) {
    const auto message=Message::fromJson(QByteArray::fromStdString(bytes)); const auto p=message.params();
    InboxItem i; i.id=id;i.type=s(message.type());i.from=s(p.value("FROM").toString());i.to=s(p.value("TO").toString());
    i.text=s(p.value("TEXT").toString());i.path=s(p.value("PATH").toString());i.grid=s(p.value("GRID").toString());i.command=s(p.value("CMD").toString());
    i.utcMs=p.value("UTC_MS").toLongLong();
    if(!i.utcMs) { auto date=QDateTime::fromString(p.value("UTC").toString(),"yyyy-MM-dd HH:mm:ss");date.setTimeZone(QTimeZone("UTC"));i.utcMs=date.toMSecsSinceEpoch(); }
    i.dialHz=p.value("DIAL").toLongLong();i.offsetHz=p.value("OFFSET").toInt();i.snr=p.value("SNR").toInt();i.driftSeconds=p.value("TDRIFT").toFloat();
    const auto mode=p.value("SUBMODE").toInt();i.speed=mode==1 ? Speed::Fast : mode==2 ? Speed::Turbo : mode==4 ? Speed::Slow : Speed::Normal;return i;
}
std::string qsoJson(const QsoEntry& e) {
    QJsonObject extra;for(const auto& [name,value]:e.additional)extra[q(name)]=q(value);
    return QJsonDocument(QJsonObject{{"additional",extra},{"on",double(e.onMs)},{"off",double(e.offMs)},{"frequency",double(e.frequencyHz)},
        {"call",q(e.call)},{"grid",q(e.grid)},{"sent",q(e.sent)},{"received",q(e.received)},{"name",q(e.name)},
        {"comments",q(e.comments)},{"station",q(e.stationCall)},{"stationGrid",q(e.stationGrid)},{"operator",q(e.operatorCall)}}).toJson(QJsonDocument::Compact).toStdString();
}
QsoEntry qsoRead(std::int64_t id,const std::string& bytes) {
    const auto o=QJsonDocument::fromJson(QByteArray::fromStdString(bytes)).object();QsoEntry e;
    e.id=id;e.onMs=o["on"].toInteger();e.offMs=o["off"].toInteger();e.frequencyHz=o["frequency"].toInteger();
    e.call=s(o["call"].toString());e.grid=s(o["grid"].toString());e.sent=s(o["sent"].toString());e.received=s(o["received"].toString());
    e.name=s(o["name"].toString());e.comments=s(o["comments"].toString());e.stationCall=s(o["station"].toString());e.stationGrid=s(o["stationGrid"].toString());e.operatorCall=s(o["operator"].toString());const auto extra=o["additional"].toObject();for(auto it=extra.begin();it!=extra.end();++it)e.additional[s(it.key())]=s(it.value().toString());return e;
}
std::string csv(const std::string& input) { auto text=input;std::size_t pos=0;while((pos=text.find('"',pos))!=std::string::npos){text.insert(pos,"\"");pos+=2;}return '"'+text+'"'; }
std::string band(std::int64_t hz) {
    for(const auto& [low,high,name]:std::initializer_list<std::tuple<std::int64_t,std::int64_t,const char*>>{
        {1800000,2000000,"160m"},{3500000,4000000,"80m"},{5000000,5500000,"60m"},{7000000,7300000,"40m"},
        {10100000,10150000,"30m"},{14000000,14350000,"20m"},{18068000,18168000,"17m"},{21000000,21450000,"15m"},
        {24890000,24990000,"12m"},{28000000,29700000,"10m"},{50000000,54000000,"6m"},{70000000,71000000,"4m"},
        {144000000,148000000,"2m"},{222000000,225000000,"1.25m"},{420000000,450000000,"70cm"}}) if(hz>=low&&hz<=high)return name;
    return "";
}
}
std::string utcText(std::int64_t ms) { return utc(ms); }
std::optional<std::int64_t> parseUtc(const std::string& text) { auto date=QDateTime::fromString(q(text),"yyyy-MM-dd HH:mm:ss");date.setTimeZone(QTimeZone("UTC"));if(!date.isValid())return {};return date.toMSecsSinceEpoch(); }
std::string oneLine(std::string text) {
    std::string result; bool space=false;
    for(unsigned char c:text) { if(std::isspace(c))space=!result.empty();else {if(space)result+=' ';result+=static_cast<char>(c);space=false;} }return result;
}
std::string wireText(std::string text) {
    for(auto& c:text)if(c=='\n'||c=='\r'||c=='\t')c=' ';
    const auto end=text.find_last_not_of(' ');return end==std::string::npos?std::string{}:text.substr(0,end+1);
}
std::string ageText(std::int64_t now,std::int64_t then){const auto delta=std::max<std::int64_t>(0,(now-then)/1000);if(delta>=86400)return std::to_string(delta/86400)+"d";if(delta>=3600)return std::to_string(delta/3600)+"h";if(delta>=60)return std::to_string(delta/60)+"m";if(delta>=15)return std::to_string(delta-delta%15)+"s";return "now";}
std::string baseCall(std::string call) {
    const auto parts=q(call).split('/');QString best;
    for(const auto& part:parts) { bool digit=false,letter=false;for(auto c:part){digit|=c.isDigit();letter|=c.isLetter();}if(digit&&letter&&part.size()>best.size())best=part; }
    return best.isEmpty() ? call : s(best);
}
bool matchesInboxCall(const InboxItem& item,const std::string& filter) {
    const auto call=s(q(filter).trimmed().toUpper());if(call.empty())return true;
    const auto from=s(q(item.from).trimmed().toUpper()),to=s(q(item.to).trimmed().toUpper());
    return from==call||to==call||baseCall(from)==baseCall(call)||baseCall(to)==baseCall(call);
}
class MessageStore::Impl {
public:
    mutable std::recursive_mutex mutex;
    sqlite3* db=nullptr; std::string directory;
    std::uint64_t inboxRevision=0,metadataRevision=0;
    std::map<std::pair<int,std::string>,std::int64_t> receivedFrames;
    std::string receiveDate;
    bool receiveHeader=true;
    void sql(const char* text) { if(sqlite3_exec(db,text,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db)); }
    explicit Impl(const std::string& path):directory(path) {
        if(!path.empty()&&!QDir().mkpath(q(path)))throw std::runtime_error("Could not create Pro message directory.");
        const auto file=path.empty() ? std::string(":memory:") : s(QDir(q(path)).filePath("inbox.db3"));
        if(sqlite3_open(file.c_str(),&db)!=SQLITE_OK) { const std::string error=sqlite3_errmsg(db);sqlite3_close(db);db=nullptr;throw std::runtime_error(error); }
        try {
            sqlite3_busy_timeout(db,3000);sql("PRAGMA foreign_keys=ON;");
            sql("CREATE TABLE IF NOT EXISTS inbox_v1(id INTEGER PRIMARY KEY AUTOINCREMENT,blob TEXT);"
                "CREATE INDEX IF NOT EXISTS idx_inbox_v1__type ON inbox_v1(json_extract(blob,'$.type'));"
                "CREATE INDEX IF NOT EXISTS idx_inbox_v1__params_from ON inbox_v1(json_extract(blob,'$.params.FROM'));"
                "CREATE INDEX IF NOT EXISTS idx_inbox_v1__params_to ON inbox_v1(json_extract(blob,'$.params.TO'));"
                "CREATE TABLE IF NOT EXISTS inbox_group_recip_v1(id INTEGER PRIMARY KEY AUTOINCREMENT,msg_id INTEGER,callsign VARCHAR(255),FOREIGN KEY(msg_id) REFERENCES inbox_v1(id) ON DELETE CASCADE);"
                "CREATE UNIQUE INDEX IF NOT EXISTS pro_group_delivery ON inbox_group_recip_v1(msg_id,callsign);"
                "CREATE TABLE IF NOT EXISTS pro_received_v1(key TEXT PRIMARY KEY,message_id INTEGER);"
                "CREATE TABLE IF NOT EXISTS pro_saved_v1(id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT,body TEXT);"
                "CREATE TABLE IF NOT EXISTS pro_qso_v1(id INTEGER PRIMARY KEY AUTOINCREMENT,blob TEXT);"
                "CREATE TABLE IF NOT EXISTS pro_state_v1(key TEXT PRIMARY KEY,value TEXT);"
                "CREATE TABLE IF NOT EXISTS pro_contacts_v1(call TEXT PRIMARY KEY,name TEXT,comments TEXT);");
        } catch(...) { sqlite3_close(db);db=nullptr;throw; }
    }
    ~Impl() { if(db)sqlite3_close(db); }
    void append(const char* name,const std::string& text,bool nativeText=false) {
        if(directory.empty())return;
        QFile file(QDir(q(directory)).filePath(name));auto flags=QIODevice::WriteOnly|QIODevice::Append;if(nativeText)flags|=QIODevice::Text;if(!file.open(flags))throw std::runtime_error(s(file.errorString()));
        const auto bytes=QByteArray::fromStdString(text+'\n');if(file.write(bytes)!=bytes.size()||!file.flush())throw std::runtime_error("Writing Pro activity log failed.");
    }
    void replace(const char* name,const std::string& text) {
        if(directory.empty())return;QSaveFile file(QDir(q(directory)).filePath(name));
        if(!file.open(QIODevice::WriteOnly))throw std::runtime_error(s(file.errorString()));
        const auto bytes=QByteArray::fromStdString(text);if(file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("Writing Pro QSO export failed.");
    }
};
MessageStore::MessageStore(const std::string& path):impl_(std::make_unique<Impl>(path)) {}
MessageStore::~MessageStore()=default;
const std::string& MessageStore::directory() const { return impl_->directory; }
std::int64_t MessageStore::put(const InboxItem& item,const std::string& key) {
    std::lock_guard lock(impl_->mutex);impl_->sql("BEGIN IMMEDIATE;");
    try {
        if(!key.empty()) { Query seen(impl_->db,"SELECT message_id FROM pro_received_v1 WHERE key=?");seen.text(1,key);if(seen.row()){const auto id=seen.number(0);impl_->sql("ROLLBACK;");return id;} }
        Query insert(impl_->db,"INSERT INTO inbox_v1(blob) VALUES(?)");insert.text(1,encode(item));insert.row();const auto id=sqlite3_last_insert_rowid(impl_->db);
        if(!key.empty()) { Query seen(impl_->db,"INSERT INTO pro_received_v1(key,message_id) VALUES(?,?)");seen.text(1,key);seen.integer(2,id);seen.row(); }
        impl_->sql("COMMIT;");++impl_->inboxRevision;return id;
    } catch(...) { impl_->sql("ROLLBACK;");throw; }
}
std::uint64_t MessageStore::inboxRevision() const {std::lock_guard lock(impl_->mutex);return impl_->inboxRevision;}
std::uint64_t MessageStore::metadataRevision() const {std::lock_guard lock(impl_->mutex);return impl_->metadataRevision;}
int MessageStore::unreadCount() const { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT count(*) FROM inbox_v1 WHERE json_extract(blob,'$.type')='UNREAD'");return query.row()?static_cast<int>(query.number(0)):0; }
std::vector<InboxItem> MessageStore::inbox(const std::string& type) const {
    std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT id,blob FROM inbox_v1 WHERE (?='' OR json_extract(blob,'$.type')=?) ORDER BY id DESC");query.text(1,type);query.text(2,type);std::vector<InboxItem> result;
    while(query.row())result.push_back(decode(query.number(0),query.value(1)));return result;
}
std::optional<InboxItem> MessageStore::message(std::int64_t id) const { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT blob FROM inbox_v1 WHERE id=?");query.integer(1,id);if(query.row())return decode(id,query.value(0));return {}; }
std::string MessageStore::messageJson(std::int64_t id) const {std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT blob FROM inbox_v1 WHERE id=?");query.integer(1,id);return query.row()?query.value(0):std::string{};}
void MessageStore::contact(const Contact& c){if(!validCallsign(c.call))throw std::invalid_argument("Invalid contact callsign.");std::lock_guard lock(impl_->mutex);Query query(impl_->db,"INSERT INTO pro_contacts_v1(call,name,comments) VALUES(?,?,?) ON CONFLICT(call) DO UPDATE SET name=excluded.name,comments=excluded.comments");query.text(1,c.call);query.text(2,c.name);query.text(3,c.comments);query.row();++impl_->metadataRevision;}
std::vector<Contact> MessageStore::contacts() const{std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT call,name,comments FROM pro_contacts_v1 ORDER BY call");std::vector<Contact> out;while(query.row())out.push_back({query.value(0),query.value(1),query.value(2)});return out;}
void MessageStore::setType(std::int64_t id,const std::string& type) {
    std::lock_guard lock(impl_->mutex);Query query(impl_->db,"UPDATE inbox_v1 SET blob=json_set(blob,'$.type',?) WHERE id=?");query.text(1,type);query.integer(2,id);query.row();++impl_->inboxRevision;
}
void MessageStore::erase(std::int64_t id) { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"DELETE FROM inbox_v1 WHERE id=?");query.integer(1,id);query.row();++impl_->inboxRevision; }
std::optional<InboxItem> MessageStore::nextFor(const std::string& call,const std::string& group,std::int64_t now) const {
    std::lock_guard lock(impl_->mutex);
    // Upstream scans the first ten exact-call messages before trying the base call.
    for(const auto& recipient:{call,baseCall(call)}){
        Query direct(impl_->db,"SELECT id,blob FROM inbox_v1 WHERE json_extract(blob,'$.type')='STORE' AND json_extract(blob,'$.params.TO')=? ORDER BY id LIMIT 10");direct.text(1,recipient);
        while(direct.row()){auto item=decode(direct.number(0),direct.value(1));if(!q(item.text).trimmed().isEmpty())return item;}
    }
    if(group.empty())return {};
    Query query(impl_->db,"SELECT id,blob FROM inbox_v1 m WHERE json_extract(blob,'$.type')='STORE' AND json_extract(blob,'$.params.TO')=? AND json_extract(blob,'$.params.UTC')>? AND NOT EXISTS(SELECT 1 FROM inbox_group_recip_v1 r WHERE r.msg_id=m.id AND r.callsign=?) ORDER BY id LIMIT 10");
    query.text(1,group);query.text(2,utc(now-48*3600000LL));query.text(3,call);
    while(query.row()){auto item=decode(query.number(0),query.value(1));if(!q(item.text).trimmed().isEmpty())return item;}return {};
}
void MessageStore::delivered(std::int64_t id,const std::string& call) {
    std::lock_guard lock(impl_->mutex);const auto item=message(id);if(!item||item->type!="STORE")return;
    if(item->to.starts_with('@')) { Query query(impl_->db,"INSERT OR IGNORE INTO inbox_group_recip_v1(msg_id,callsign) VALUES(?,?)");query.integer(1,id);query.text(2,call);query.row();++impl_->inboxRevision; }
    else setType(id,"DELIVERED");
}
std::vector<SavedMessage> MessageStore::saved() const { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT id,title,body FROM pro_saved_v1 ORDER BY id");std::vector<SavedMessage> result;while(query.row())result.push_back({query.number(0),query.value(1),query.value(2)});return result; }
std::int64_t MessageStore::save(const SavedMessage& item) {
    if(oneLine(item.text).empty())throw std::runtime_error("Saved message text is empty.");std::lock_guard lock(impl_->mutex);
    Query query(impl_->db,item.id ? "UPDATE pro_saved_v1 SET title=?,body=? WHERE id=?" : "INSERT INTO pro_saved_v1(title,body) VALUES(?,?)");query.text(1,item.title);query.text(2,item.text);if(item.id)query.integer(3,item.id);query.row();return item.id ? item.id : sqlite3_last_insert_rowid(impl_->db);
}
void MessageStore::eraseSaved(std::int64_t id) { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"DELETE FROM pro_saved_v1 WHERE id=?");query.integer(1,id);query.row(); }
void validateAdditionalFields(const AdifFields& fields){
    const std::set<std::string> reserved{"CALL","GRIDSQUARE","MODE","SUBMODE","RST_SENT","RST_RCVD","QSO_DATE","TIME_ON","QSO_DATE_OFF","TIME_OFF","BAND","FREQ","STATION_CALLSIGN","MY_GRIDSQUARE","NAME","COMMENT","OPERATOR","EOH","EOR"};
    if(fields.size()>128)throw std::runtime_error("At most 128 additional ADIF fields are supported.");
    for(const auto& [name,value]:fields){if(name.empty()||name.size()>64||name[0]<'A'||name[0]>'Z'||!std::all_of(name.begin(),name.end(),[](unsigned char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';})||reserved.contains(name))throw std::runtime_error("Additional ADIF field names must be uppercase identifiers and cannot replace standard QSO fields.");if(value.size()>65535||value.find('\0')!=std::string::npos)throw std::runtime_error("Additional ADIF value is too large or contains a null character.");}
}
AdifFields parseAdditionalFields(const std::string& text){AdifFields fields;std::istringstream lines(text);std::string line;while(std::getline(lines,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;const auto at=line.find('=');if(at==std::string::npos)throw std::runtime_error("Enter each additional ADIF field as NAME=value.");const auto name=line.substr(0,at);if(!fields.emplace(name,line.substr(at+1)).second)throw std::runtime_error("Duplicate additional ADIF field.");}validateAdditionalFields(fields);return fields;}
std::int64_t MessageStore::lastQsoId() const {std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT coalesce(max(id),0) FROM pro_qso_v1");return query.row()?query.number(0):0;}
std::vector<QsoEntry> MessageStore::qsos(std::int64_t after) const { std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT id,blob FROM pro_qso_v1 WHERE id>? ORDER BY id");query.integer(1,after);std::vector<QsoEntry> result;while(query.row())result.push_back(qsoRead(query.number(0),query.value(1)));return result; }
void MessageStore::state(const std::string& key,const std::string& value){std::lock_guard lock(impl_->mutex);Query query(impl_->db,"INSERT INTO pro_state_v1(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value");query.text(1,key);query.text(2,value);query.row();}
std::string MessageStore::state(const std::string& key) const{std::lock_guard lock(impl_->mutex);Query query(impl_->db,"SELECT value FROM pro_state_v1 WHERE key=?");query.text(1,key);return query.row()?query.value(0):std::string{};}
void MessageStore::eraseContact(const std::string& call){std::lock_guard lock(impl_->mutex);Query query(impl_->db,"DELETE FROM pro_contacts_v1 WHERE call=?");query.text(1,call);query.row();if(sqlite3_changes(impl_->db))++impl_->metadataRevision;}
int MessageStore::importQsos(const std::vector<QsoEntry>& entries){std::lock_guard lock(impl_->mutex);std::set<std::string> known;for(const auto& e:qsos())known.insert(qsoJson(e));int count=0;impl_->sql("BEGIN IMMEDIATE");try{for(const auto& e:entries){if(e.call.empty()||e.frequencyHz<1||e.onMs<1||e.offMs<e.onMs)throw std::runtime_error("Invalid imported QSO.");validateAdditionalFields(e.additional);const auto json=qsoJson(e);if(!known.insert(json).second)continue;Query insert(impl_->db,"INSERT INTO pro_qso_v1(blob) VALUES(?)");insert.text(1,json);insert.row();++count;}impl_->sql("COMMIT");}catch(...){impl_->sql("ROLLBACK");throw;}if(count)++impl_->metadataRevision;exportLogs();return count;}
std::int64_t MessageStore::logQso(const QsoEntry& item) {
    validateAdditionalFields(item.additional);
    if(item.call.empty()||item.frequencyHz<1||item.onMs<1||item.offMs<item.onMs)throw std::runtime_error("QSO needs a callsign, frequency and valid UTC start/end times.");
    std::lock_guard lock(impl_->mutex);if(item.id){Query exists(impl_->db,"SELECT id FROM pro_qso_v1 WHERE id=?");exists.integer(1,item.id);if(!exists.row())throw std::runtime_error("QSO no longer exists.");Query update(impl_->db,"UPDATE pro_qso_v1 SET blob=? WHERE id=?");update.text(1,qsoJson(item));update.integer(2,item.id);update.row();++impl_->metadataRevision;exportLogs();return item.id;}Query query(impl_->db,"INSERT INTO pro_qso_v1(blob) VALUES(?)");query.text(1,qsoJson(item));query.row();const auto id=sqlite3_last_insert_rowid(impl_->db);++impl_->metadataRevision;exportLogs();return id;
}
std::string MessageStore::adif(const QsoEntry& e) {
    validateAdditionalFields(e.additional);
    std::string out;const auto field=[&](const char* name,const std::string& value) { if(!value.empty())out+="<"+std::string(name)+":"+std::to_string(value.size())+">"+value+" "; };
    field("call",e.call);field("gridsquare",e.grid);field("mode","MFSK");field("submode","JS8");field("rst_sent",e.sent);field("rst_rcvd",e.received);
    field("qso_date",utc(e.onMs,"yyyyMMdd"));field("time_on",utc(e.onMs,"HHmmss"));field("qso_date_off",utc(e.offMs,"yyyyMMdd"));field("time_off",utc(e.offMs,"HHmmss"));
    field("band",band(e.frequencyHz));field("freq",s(QString::number(e.frequencyHz/1e6,'f',6)));field("station_callsign",e.stationCall);field("my_gridsquare",e.stationGrid);
    field("name",e.name);field("comment",e.comments);field("operator",e.operatorCall);for(const auto& [name,value]:e.additional)field(name.c_str(),value);return out+"<eor>\n";
}
void MessageStore::exportLogs() {
    std::lock_guard lock(impl_->mutex);std::string adi="JS8call Pro ADIF Export<eoh>\n",plain;
    for(const auto& e:qsos()) { adi+=adif(e);plain+=utc(e.onMs,"yyyy-MM-dd")+","+utc(e.onMs,"HH:mm:ss")+","+utc(e.offMs,"yyyy-MM-dd")+","+utc(e.offMs,"HH:mm:ss")+","+csv(e.call)+","+csv(e.grid)+","+s(QString::number(e.frequencyHz/1e6,'f',6))+",JS8,"+csv(e.sent)+","+csv(e.received)+","+csv(e.comments)+","+csv(e.name)+"\n"; }
    impl_->replace("js8call_log.adi",adi);impl_->replace("js8call.log",plain);
}
void MessageStore::logReceiveFrame(const JS8::Event::Decoded& frame,const std::string& formatted,std::int64_t observed,std::int64_t dial,int drift,bool enabled){
    std::lock_guard lock(impl_->mutex);
    std::erase_if(impl_->receivedFrames,[&](const auto& item){return (observed-item.second)/1000>mode(static_cast<Speed>(item.first.first)).periodSeconds;});
    const auto key=std::pair{frame.mode,frame.data};
    // Upstream uses QDateTime::secsTo (whole seconds), including the effective
    // 8-second Normal-mode boundary for its 7.5-second comparison threshold.
    if(const auto i=impl_->receivedFrames.find(key);i!=impl_->receivedFrames.end()&&(observed-i->second)/1000<mode(static_cast<Speed>(frame.mode)).periodSeconds*.5)return;
    impl_->receivedFrames[key]=observed;if(!enabled)return;
    const auto now=observed+drift;const auto date=utc(now,"yyyy-MM-dd");std::string line;
    if(impl_->receiveHeader||impl_->receiveDate!=date){
        QString header;QTextStream out(&header);out<<q(utc(now))<<"  "<<qSetRealNumberPrecision(12)<<(dial/1.e6)<<" MHz  JS8";out.flush();line=s(header)+"\n";
    }
    line+=date+" "+formatted;impl_->append("ALL.TXT",line,true);impl_->receiveHeader=false;impl_->receiveDate=date;
}
void MessageStore::logDirected(const DirectedLog& record,std::int64_t now,std::int64_t dial,int selectedOffset,const std::string& eot){
    const auto catalog=commandCatalog();if(record.from=="<....>"||record.to=="<....>"||std::none_of(catalog.begin(),catalog.end(),[&](const auto& spec){return spec.token==record.command;}))return;
    std::string text=record.from+": "+record.to+record.command;
    if(!record.extra.empty())text+=' '+record.extra;if(!record.text.empty())text+=' '+record.text;
    if(record.bits&2){auto trimmed=q(text);while(!trimmed.isEmpty()&&trimmed.back().isSpace())trimmed.chop(1);text=s(trimmed)+' '+eot+' ';}
    const auto line=utc(now)+"\t"+s(QLocale().toString(dial/1.e6,'f',6))+"\t"+std::to_string(selectedOffset)+"\t"+formatSignalReport(record.snr)+"\t"+text;
    std::lock_guard lock(impl_->mutex);impl_->append("DIRECTED.TXT",line,true);
}
void MessageStore::clearLog(bool qsos){std::lock_guard lock(impl_->mutex);if(qsos){impl_->sql("DELETE FROM pro_qso_v1");if(sqlite3_changes(impl_->db))++impl_->metadataRevision;exportLogs();}else{impl_->replace("ALL.TXT","");impl_->receiveHeader=true;}}
void MessageStore::logTransmit(const std::string& text,std::int64_t ms,std::int64_t dial,bool completed) {
    std::lock_guard lock(impl_->mutex);impl_->append("ALL.TXT",utc(ms)+"  Transmitting "+s(QString::number(dial/1e6,'f',6))+" MHz JS8: "+oneLine(text)+(completed ? "" : " [HALTED / INCOMPLETE]"));
}
}
