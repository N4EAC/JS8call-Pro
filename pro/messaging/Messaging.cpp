// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the command, relay, inbox and repeat workflows in upstream mainwindow.cpp.
#include "core/Version.h"
#include "messaging/Messaging.h"
#include "core/Frequency.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
namespace js8pro {
namespace {
std::string trim(std::string text) { const auto a=text.find_first_not_of(" \r\n\t");if(a==std::string::npos)return "";const auto b=text.find_last_not_of(" \r\n\t");return text.substr(a,b-a+1); }
std::string upper(std::string s) { std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return std::toupper(c);});return s; }
bool contains(const std::vector<std::string>& list,const std::string& call) { return std::find(list.begin(),list.end(),call)!=list.end()||std::find(list.begin(),list.end(),baseCall(call))!=list.end(); }

std::string snr(int value) { return formatSignalReport(value); }
bool higherPriority(const PendingMessage& a,const PendingMessage& b) {
    if(a.priority!=b.priority)return a.priority>b.priority;
    return a.queuedMs>b.queuedMs; // Upstream's equal-priority timestamp heap is newest first.
}
std::string identity(const Activity& a) { return std::to_string(a.utcMs)+"|"+a.from+"|"+a.to+"|"+a.command+"|"+a.payload; }
std::vector<std::string> relayPath(const std::string& from,const std::string& body) {
    std::vector<std::string> result{from};std::vector<std::string> extra;
    static const std::regex marker(R"((?:\*DE\*|VIA)\s+([A-Z0-9/]+))");
    for(auto i=std::sregex_iterator(body.begin(),body.end(),marker);i!=std::sregex_iterator();++i)if(validCallsign((*i)[1].str()))extra.push_back((*i)[1].str());
    result.insert(result.end(),extra.rbegin(),extra.rend());return result;
}
std::string join(const std::vector<std::string>& values,const char* separator) { std::string out;for(const auto& v:values){if(!out.empty())out+=separator;out+=v;}return out; }
}
std::string cqMessageTemplate(const std::string& source){
    auto text=upper(trim(source));std::size_t at=0;
    while((at=text.find("CQCQCQ",at))!=std::string::npos){text.replace(at,6,"CQ CQ CQ");at+=8;}
    return text.empty()?"CQ CQ CQ <MYGRID4>":text;
}
bool validGroupAddress(const std::string& call){return call.size()>1&&call.size()<=9&&call.front()=='@'&&std::all_of(call.begin()+1,call.end(),[](unsigned char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='/';});}
void setGroupSubscription(MessagingSettings& settings,const std::string& address,bool enabled){
    const auto call=upper(trim(address));if(!validGroupAddress(call))throw std::invalid_argument("Enter a valid @GROUP (2–9 characters).");
    if(call=="@ALLCALL"){settings.avoidAllcall=!enabled;return;}
    std::erase_if(settings.groups,[&](const auto& value){return upper(trim(value))==call;});
    if(enabled)settings.groups.push_back(call);
    for(auto& value:settings.groups)value=upper(trim(value));std::sort(settings.groups.begin(),settings.groups.end());settings.groups.erase(std::unique(settings.groups.begin(),settings.groups.end()),settings.groups.end());
}
std::vector<std::string> subscribedGroups(const MessagingSettings& settings){
    std::set<std::string> unique;for(const auto& value:settings.groups){const auto call=upper(trim(value));if(call!="@ALLCALL"&&validGroupAddress(call))unique.insert(call);}
    std::vector<std::string> result;if(!settings.avoidAllcall)result.push_back("@ALLCALL");result.insert(result.end(),unique.begin(),unique.end());return result;
}
MessagingService::MessagingService(unsigned seed):store_(std::make_shared<MessageStore>()),random_(seed) {}
void MessagingService::open(const std::string& path) { auto store=std::make_shared<MessageStore>(path);std::lock_guard lock(mutex_);store_=std::move(store);cancelWeather();pending_.clear();inFlight_.clear();seen_.clear();receiving_.clear();directedReceiving_.clear();heard_.clear();heardBands_.clear();allcallReplied_.clear();allcallOrder_.clear();allcallCost_=0;bandActivity_.clear();directedOffsets_.clear();directedOrder_.clear(); }
std::shared_ptr<MessageStore> MessagingService::store() const { std::lock_guard lock(mutex_);return store_; }
MessagingSettings MessagingService::settings() const { std::lock_guard lock(mutex_);return settings_; }
bool MessagingService::recentlyRepliedAllcall(const std::string& call,std::int64_t now) {
    const auto found=allcallReplied_.find(call);if(found==allcallReplied_.end())return false;
    std::erase(allcallOrder_,call);allcallOrder_.push_back(call); // QCache access updates LRU order.
    return now-found->second.when<900000;
}
void MessagingService::rememberAllcall(const std::string& call,std::int64_t now,int cost) {
    if(const auto found=allcallReplied_.find(call);found!=allcallReplied_.end()){allcallCost_-=found->second.cost;allcallReplied_.erase(found);std::erase(allcallOrder_,call);}
    while(allcallCost_+cost>100&&!allcallOrder_.empty()) {
        const auto oldest=allcallOrder_.front();allcallOrder_.pop_front();
        if(const auto found=allcallReplied_.find(oldest);found!=allcallReplied_.end()){allcallCost_-=found->second.cost;allcallReplied_.erase(found);}
    }
    allcallReplied_[call]={now,cost};allcallOrder_.push_back(call);allcallCost_+=cost;
}
std::int64_t MessagingService::schedule(std::int64_t now,int minutes,Speed speed) {
    if(minutes<=0)return 0;
    const auto period=mode(speed).periodSeconds*1000LL;
    // nextTransmitCycle: discard fractional seconds, round strictly up, then +1 s.
    return ((now+driftMs_)/period+1)*period+1000+minutes*60000LL-driftMs_;
}
void MessagingService::updateContext(const MessagingContext& c,std::int64_t now) {
    std::lock_guard lock(mutex_);
    if(!c.armed||!c.monitoring||c.replay)cancelWeather();
    if(driftMs_!=c.station.driftMs||timingSpeed_!=c.station.speed) {
        driftMs_=c.station.driftMs;timingSpeed_=c.station.speed;resetTimers(c.station.speed,now);
    }
    if(!mode(c.station.speed).heartbeat) {
        settings_.heartbeats=false;heartbeatPaused_=false;nextHeartbeat_=0;
        std::erase_if(pending_,[](const auto& p){return p.reason=="Heartbeat"||p.reason=="Heartbeat ACK";});
    }
    if(selectedCall_==c.selectedCall)return;
    selectedCall_=c.selectedCall;
    if(selectedCall_.empty()) {
        if(heartbeatPaused_){heartbeatPaused_=false;settings_.heartbeats=true;nextHeartbeat_=schedule(now,settings_.heartbeatMinutes,c.station.speed);}
    } else if(settings_.pauseDuringQso) {
        if(settings_.heartbeats){heartbeatPaused_=true;settings_.heartbeats=false;nextHeartbeat_=0;}
        settings_.cqEnabled=false;nextCq_=0;
        std::erase_if(pending_,[](const auto& p){return p.reason=="CQ"||(p.reason=="Heartbeat"&&!p.manual);});
    }
}
void MessagingService::framesPrepared(Speed speed,std::int64_t now) {
    // JS8HB_RESET_HB_TIMER_ON_TX is not enabled in the pinned checkout.
    resetTimers(speed,now,false);
}
void MessagingService::markDirectedOffset(int offset,std::int64_t now) {
    std::lock_guard lock(mutex_);
    for(const int bucket:{offset/10*10,offset/10*10+10}) {
        std::erase(directedOrder_,bucket);directedOrder_.push_back(bucket);directedOffsets_[bucket]=now;
        while(directedOrder_.size()>10){directedOffsets_.erase(directedOrder_.front());directedOrder_.pop_front();}
    }
}
void MessagingService::configure(const MessagingSettings& prefs,std::int64_t now,Speed speed,bool cancelPausedHeartbeat) {
    if(prefs.heartbeatMinutes<0||prefs.heartbeatMinutes>1440||prefs.cqMinutes<0||prefs.cqMinutes>1440||prefs.watchdogMinutes<0||prefs.watchdogMinutes>1440||prefs.callsignAgingMinutes<0||prefs.callsignAgingMinutes>1440||prefs.activityAgingMinutes<0||prefs.activityAgingMinutes>1440)throw std::invalid_argument("Messaging intervals must be 0–1440 minutes.");
    std::lock_guard lock(mutex_);if(cancelPausedHeartbeat||(settings_.heartbeatNetworking&&!prefs.heartbeatNetworking))heartbeatPaused_=false;const bool restorePaused=!prefs.pauseDuringQso&&heartbeatPaused_;const bool hbChanged=prefs.heartbeats!=settings_.heartbeats||prefs.heartbeatMinutes!=settings_.heartbeatMinutes||restorePaused;
    const bool cqChanged=prefs.cqMinutes!=settings_.cqMinutes||prefs.cqEnabled!=settings_.cqEnabled;
    if(prefs.confirmation&&!settings_.confirmation)for(auto& p:pending_)if(!p.manual){p.approved=false;p.approvalDeadlineMs=now+90000;p.expiresMs=now+120000;}
    if(settings_.weatherReplies!=prefs.weatherReplies||settings_.autoReply!=prefs.autoReply)cancelWeather();
    settings_=prefs;if(restorePaused){heartbeatPaused_=false;settings_.heartbeats=true;}
    for(auto* list:{&settings_.groups,&settings_.allow,&settings_.block,&settings_.heartbeatBlock}) for(auto& value:*list)value=upper(trim(value));
    if(hbChanged)nextHeartbeat_=settings_.heartbeats ? schedule(now,prefs.heartbeatMinutes,speed) : 0;
    if(cqChanged)nextCq_=prefs.cqEnabled ? schedule(now,prefs.cqMinutes,speed) : 0;
    std::erase_if(pending_,[&](const auto& p){return (!prefs.autoReply&&p.requiresAuto)||(!prefs.heartbeats&&p.reason=="Heartbeat"&&!p.manual)||((!prefs.heartbeatAcks||!prefs.heartbeatNetworking)&&p.reason=="Heartbeat ACK")||(!prefs.relay&&p.reason=="Relay")||(!prefs.cqEnabled&&p.reason=="CQ");});
    if(!lastUser_)lastUser_=now;
}
void MessagingService::touch(std::int64_t now) { std::lock_guard lock(mutex_);lastUser_=now;watchdog_=false; }
void MessagingService::queue(std::string text,std::string reason,const MessagingContext& context,std::int64_t now,int priority,std::int64_t delivery,std::string recipient,bool manual,int offset) {
    text=wireText(upper(text));if(text.empty()||pending_.size()>=128)return;
    if(std::any_of(pending_.begin(),pending_.end(),[&](const auto& p){return p.text==text;})||std::any_of(inFlight_.begin(),inFlight_.end(),[&](const auto& item){return item.second.text==text;}))return;
    PendingMessage p;p.id=nextId_++;p.text=std::move(text);p.reason=std::move(reason);p.priority=priority;p.offsetHz=offset;p.queuedMs=now+context.station.driftMs;p.dueMs=now;p.expiresMs=now+120000;
    p.dialHz=context.station.requestedDialHz;p.stationCall=context.station.settings.callsign;
    p.deliveryId=delivery;p.recipient=std::move(recipient);p.manual=manual;p.requiresAuto=!manual&&p.reason!="Heartbeat"&&p.reason!="CQ";p.approved=manual||!settings_.confirmation;p.approvalDeadlineMs=p.approved?0:now+90000;
    pending_.push_back(std::move(p));
}
void MessagingService::resetTimers(Speed speed,std::int64_t now,bool heartbeat){std::lock_guard lock(mutex_);if(heartbeat)nextHeartbeat_=settings_.heartbeats?schedule(now,settings_.heartbeatMinutes,speed):0;nextCq_=settings_.cqEnabled?schedule(now,settings_.cqMinutes,speed):0;}
void MessagingService::changeDial(std::int64_t oldDial,std::int64_t newDial){
    std::lock_guard lock(mutex_);cancelWeather();pending_.clear();inFlight_.clear();receiving_.clear();directedReceiving_.clear();bandActivity_.clear();directedOffsets_.clear();directedOrder_.clear();
    const auto before=bandForFrequency(oldDial),after=bandForFrequency(newDial);
    if(before!=after){heardBands_[before]=std::move(heard_);const auto found=heardBands_.find(after);heard_=found==heardBands_.end()?std::map<std::string,Activity>{}:found->second;}
    for(auto& [call,a]:heard_){a.offsetHz-=newDial-(a.dialHz?a.dialHz:oldDial);a.dialHz=newDial;}
}
void MessagingService::clearHeard(const std::string& call,bool allBands){
    std::lock_guard lock(mutex_);if(call.empty())heard_.clear();else heard_.erase(call);
    if(allBands){if(call.empty()){heardBands_.clear();bandActivity_.clear();directedOffsets_.clear();directedOrder_.clear();}else for(auto& [band,items]:heardBands_)items.erase(call);}
}

bool MessagingService::offsetFree(int hz,const MessagingContext& c,std::int64_t now) const {
    if(hz==c.station.offsetHz)return true;
    if(const auto i=directedOffsets_.find(hz/10*10);i!=directedOffsets_.end()&&now-i->second<120000)return true;
    for(const auto& [offset,last]:bandActivity_)if(now-last<30000&&std::abs(offset-hz)<50)return false;
    return true;
}
int MessagingService::heartbeatOffset(const MessagingContext& c,std::int64_t now,bool ack) {
    // sendHeartbeat retains an operator offset <=1000, before the anywhere option.
    if(settings_.heartbeatAnywhere||(!ack&&c.station.offsetHz<=1000))return c.station.offsetHz;
    constexpr int minimum=500,maximum=1000,width=50,slots=(maximum-minimum)/width;
    for(int i=0;i<slots;++i){const int hz=minimum+width*(random_()%slots);if(offsetFree(hz,c,now))return hz;}
    for(int i=0;i<slots;++i){const int hz=minimum+random_()%(maximum-minimum);if(offsetFree(hz,c,now))return hz;}
    return minimum;
}
void MessagingService::receiveFrame(const JS8::Event::Decoded& frame,const MessagingContext& c,std::int64_t now,bool replay){
    if(replay||c.replay)return;std::lock_guard lock(mutex_);
    store_->logReceiveFrame(frame,receiveFrameLogText(frame),now,c.station.requestedDialHz,c.station.driftMs,settings_.writeLogs);
}
void MessagingService::receiveDirectedLog(const Activity& a,const MessagingContext& c,std::int64_t now){
    if(a.replay||c.replay||a.missingFrame||!a.directedLog)return;std::lock_guard lock(mutex_);
    if(settings_.writeLogs)store_->logDirected(*a.directedLog,now+c.station.driftMs,c.station.requestedDialHz,c.station.offsetHz,c.eot);
}
void MessagingService::receive(const Activity& a,const MessagingContext& c,std::int64_t now) {
    if(a.replay||c.replay)return;std::lock_guard lock(mutex_);
    const auto mine=upper(c.station.settings.callsign);
    std::erase_if(directedReceiving_,[&](const auto& item){return item.second<=now;});
    if(a.missingFrame){receiving_.erase(a.messageId);directedReceiving_.erase(a.messageId);return;}
    bandActivity_[a.offsetHz]=now;std::erase_if(bandActivity_,[&](const auto& item){return now-item.second>=30000;});
    if(!a.complete) {
        const auto expires=now+std::max(90000,3*mode(a.speed).periodSeconds*1000);
        if(a.compoundBuffered||(!a.command.empty()&&!a.to.empty()))directedReceiving_[a.messageId]=expires;
        if(a.to==mine||a.to==baseCall(mine)||a.to=="<....>")receiving_[a.messageId]=expires;
        return;
    }
    receiving_.erase(a.messageId);
    directedReceiving_.erase(a.messageId);
    if(a.to==mine||a.to==baseCall(mine)){directedOffsets_.erase(a.offsetHz/10*10);directedOffsets_.erase(a.offsetHz/10*10+10);}
    if(!a.checksumValid||!a.sequenceValid||a.from=="<....>"||a.to=="<....>")return;
    const auto key=identity(a);if(seen_.contains(key))return;seen_[key]=now;std::erase_if(seen_,[&](const auto& x){return x.second+3600000<now;});
    if(!validCallsign(a.from)||baseCall(a.from)==baseCall(mine))return;
    auto heard=a;heard.dialHz=c.station.requestedDialHz;if(heard.grid.empty())if(const auto old=heard_.find(a.from);old!=heard_.end())heard.grid=old->second.grid;heard_[a.from]=heard;
    const bool all=a.to=="@ALLCALL"||a.to=="@HB",toMe=a.to==mine||a.to==baseCall(mine),toGroup=contains(settings_.groups,a.to);
    if(!all&&!toMe&&!toGroup)return;
    if(!all) {
        settings_.cqEnabled=false;nextCq_=0;std::erase_if(pending_,[](const auto& p){return p.reason=="CQ";});
        if(settings_.heartbeats&&settings_.heartbeatMinutes>0)nextHeartbeat_=schedule(now,settings_.heartbeatMinutes,c.station.speed);
    }
    if(settings_.avoidAllcall&&all&&a.command!=" HEARTBEAT"&&a.command!=" HB"&&a.command!=" CQ")return;
    if(a.lowConfidence)return;
    if(!settings_.allow.empty()&&!contains(settings_.allow,a.from))return;
    if(contains(settings_.block,a.from))return;
    if(all&&recentlyRepliedAllcall(a.from,now))return;
    // Upstream drops commands while idle; they must not replay when the operator returns.
    if(!lastUser_)lastUser_=now;
    if(settings_.watchdogMinutes&&now-lastUser_>=settings_.watchdogMinutes*60000LL)watchdog_=true;
    if(watchdog_)return;
    if(settings_.weatherReplies&&settings_.autoReply&&toMe&&a.command==" ")if(auto query=parseWeatherQuery(a.payload,c.station.settings.grid)){
        if(!weatherReady(c,now,a.from)||weatherRequests_.size()>=4||(lastWeather_&&now-lastWeather_<5000))return;
        const auto sender=baseCall(a.from);if(const auto i=weatherSenders_.find(sender);i!=weatherSenders_.end()&&now-i->second<30000)return;
        std::erase_if(weatherSenders_,[&](const auto& entry){return now-entry.second>=30000;});weatherSenders_[sender]=now;lastWeather_=now;
        WeatherReplyRequest request{nextId_++,weatherGeneration_,*query,a.from,c.station.settings.callsign,c.station.requestedDialHz,now+120000};weatherRequests_[request.id]=std::move(request);return;
    }
    command(a,c,now);
}
void MessagingService::cancelWeather(){++weatherGeneration_;weatherRequests_.clear();weatherStarted_.clear();std::erase_if(pending_,[](const auto& p){return p.reason=="Weather WX"||p.reason=="Weather WIND";});}
bool MessagingService::weatherReady(const MessagingContext& c,std::int64_t now,const std::string& sender) const {
    return settings_.weatherReplies&&settings_.autoReply&&c.armed&&c.monitoring&&c.radioReady&&!c.replay&&!c.busy&&!watchdog_&&
        (!settings_.watchdogMinutes||!lastUser_||now-lastUser_<settings_.watchdogMinutes*60000LL)&&c.station.draft.empty()&&receiving_.empty()&&inFlight_.empty()&&validCallsign(c.station.settings.callsign)&&!c.station.settings.grid.empty()&&
        (sender.empty()||((settings_.allow.empty()||contains(settings_.allow,sender))&&!contains(settings_.block,sender)));
}
std::optional<WeatherReplyRequest> MessagingService::takeWeatherRequest(const MessagingContext& c,std::int64_t now){
    std::lock_guard lock(mutex_);std::erase_if(weatherRequests_,[&](const auto& e){const auto& r=e.second;return r.expiresMs<=now||r.generation!=weatherGeneration_||r.stationCall!=c.station.settings.callsign||r.dialHz!=c.station.requestedDialHz;});
    std::erase_if(weatherStarted_,[&](auto id){return !weatherRequests_.contains(id);});
    for(const auto& [id,r]:weatherRequests_)if(!weatherStarted_.contains(id)&&weatherReady(c,now,r.sender)){weatherStarted_.insert(id);return r;}return {};
}
bool MessagingService::completeWeatherRequest(const WeatherReplyRequest& r,const std::string& bulletin,const MessagingContext& c,std::int64_t now){
    std::lock_guard lock(mutex_);const auto found=weatherRequests_.find(r.id);if(found==weatherRequests_.end()||!weatherStarted_.contains(r.id))return false;
    const auto expected=found->second;weatherRequests_.erase(found);weatherStarted_.erase(r.id);
    if(expected.generation!=weatherGeneration_||r.generation!=expected.generation||expected.expiresMs<=now||expected.stationCall!=c.station.settings.callsign||expected.dialHz!=c.station.requestedDialHz||!weatherReady(c,now,expected.sender))return false;
    if(bulletin.empty()||bulletin.size()>512||bulletin.find_first_of("\r\n")!=std::string::npos)return false;
    const auto before=nextId_;queue(expected.sender+" "+bulletin,expected.query.windOnly?"Weather WIND":"Weather WX",c,now,messagePriorityNormal,0,expected.sender);
    if(nextId_==before)return false;pending_.back().weatherGeneration=weatherGeneration_;pending_.back().expiresMs=std::min(pending_.back().expiresMs,expected.expiresMs);return true;
}
bool MessagingService::weatherTransmissionValid(std::uint64_t id,const MessagingContext& c,std::int64_t now,bool started) const {
    std::lock_guard lock(mutex_);const auto i=inFlight_.find(id);if(i==inFlight_.end()||!i->second.weatherGeneration)return false;const auto& p=i->second;
    return p.weatherGeneration==weatherGeneration_&&settings_.weatherReplies&&settings_.autoReply&&c.armed&&c.monitoring&&!c.replay&&!watchdog_&&
        (!settings_.watchdogMinutes||!lastUser_||now-lastUser_<settings_.watchdogMinutes*60000LL)&&c.station.draft.empty()&&
        p.stationCall==c.station.settings.callsign&&p.dialHz==c.station.requestedDialHz&&(started||p.expiresMs>now)&&
        (settings_.allow.empty()||contains(settings_.allow,p.recipient))&&!contains(settings_.block,p.recipient);
}
void MessagingService::command(const Activity& a,const MessagingContext& c,std::int64_t now,const std::string& route,int depth) {
    if(depth>8)return;
    const auto mine=c.station.settings.callsign;
    const bool all=a.to=="@ALLCALL"||a.to=="@HB",toGroup=contains(settings_.groups,a.to);
    const auto body=trim(a.payload),replyTo=route.empty() ? a.from : route;
    const auto path=relayPath(a.from,body);const auto routePath=join(path,">");const auto origin=route.empty() ? a.from : route.substr(route.find_last_of('>')+1);
    const auto storeMessage=[&](std::string type,std::string to,std::string text) {
        InboxItem item;item.type=type;item.from=a.from;item.to=std::move(to);item.text=std::move(text);item.path=route.empty() ? routePath : route;item.grid=a.grid;item.command=a.command==" MSG"?" MSG ":a.command;
        item.utcMs=a.utcMs;item.dialHz=c.station.requestedDialHz;item.offsetHz=a.offsetHz;item.snr=a.snr;item.speed=a.speed;item.driftSeconds=a.driftSeconds;
        return store_->put(item,identity(a)+"|"+type);
    };
    std::string reply;std::string reason="Reply";int priority=messagePriorityNormal;std::int64_t delivery=0;std::string recipient;
    if(a.command==" MSG"&&!all) { storeMessage("UNREAD",a.to,body);reply=(route.empty()?routePath:route)+" ACK"; }
    else if(a.command==" MSG TO:"&&!all&&settings_.storeForward&&settings_.relay) {
        const auto space=body.find(' ');if(space==std::string::npos)return;const auto to=body.substr(0,space);const auto text=trim(body.substr(space+1));
        if((!validCallsign(to)&&!validGroupAddress(to))||text.empty())return;
        storeMessage("STORE",validGroupAddress(to) ? to : baseCall(to),text);reply=(route.empty() ? routePath : route)+" ACK";
    } else if(a.command==">"&&!all&&settings_.relay) {
        std::set<std::string> visited;for(const auto& call:path) { if(baseCall(call)==baseCall(mine)||!visited.insert(baseCall(call)).second)return; }if(path.size()>=8)return;
        const auto delimiter=body.find_first_of("> ");const auto next=body.substr(0,delimiter);
        if(delimiter!=std::string::npos&&validCallsign(next)&&!toGroup) {
            if(baseCall(next)==baseCall(mine)||visited.contains(baseCall(next)))return;
            reply=next+">"+body.substr(delimiter+1)+" *DE* "+a.from;reason="Relay";
        } else if(!body.starts_with("ACK")) {
            // Use the preserved wire catalogue, including aliases and commands
            // that intentionally produce no response (e.g. NACK).
            static const auto commands=[] {
                auto entries=commandCatalog();std::erase_if(entries,[](const auto& entry){return !entry.autoreply;});
                std::stable_sort(entries.begin(),entries.end(),[](const auto& x,const auto& y){return x.token.size()>y.token.size();});return entries;
            }();
            for(const auto& entry:commands){
                const auto cmd=trim(entry.token);
                if(body==cmd||body.starts_with(cmd+" ")||(cmd=="MSG TO:"&&body.starts_with(cmd))){
                    auto relayed=a;relayed.command=entry.code==0?" SNR?":entry.code==12?" QUERY MSGS":entry.token;
                    relayed.payload=trim(body.substr(cmd.size()));command(relayed,c,now,routePath,depth+1);return;
                }
            }
            storeMessage("UNREAD",a.to,body);reply=routePath+" ACK";
        }
    } else if(a.command==" ACK"||a.command==" HEARTBEAT SNR"||a.command==" CQ")return;
    else if(a.command==" SNR?"&&!all)reply=replyTo+" SNR "+snr(a.snr);
    else if(a.command==" INFO?"&&!all&&!c.station.settings.info.empty())reply=replyTo+" INFO "+expand(c.station.settings.info,c,now);
    else if(a.command==" STATUS?"&&!all&&!c.station.settings.status.empty())reply=replyTo+" STATUS "+expand(c.station.settings.status,c,now);
    else if(a.command==" GRID?"&&!all&&!c.station.settings.grid.empty())reply=replyTo+" GRID "+c.station.settings.grid;
    else if(a.command==" AGN?"&&!all&&!toGroup)reply=lastTx_;
    else if(a.command==" HEARING?"&&!all) {
        std::vector<Activity> heard;for(const auto& [call,item]:heard_)if(call!=a.from&&(!settings_.callsignAgingMinutes||now-item.lastUtcMs<settings_.callsignAgingMinutes*60000LL))heard.push_back(item);
        std::stable_sort(heard.begin(),heard.end(),[](const auto& x,const auto& y){return x.lastUtcMs>y.lastUtcMs;});reply=replyTo+" HEARING";for(std::size_t i=0;i<std::min<std::size_t>(4,heard.size());++i)reply+=' '+heard[i].from;
    } else if((a.command==" HEARTBEAT"||a.command==" HB")&&settings_.autoReply&&settings_.heartbeatNetworking&&settings_.heartbeatAcks&&mode(c.station.speed).heartbeat) {
        if(!directedReceiving_.empty())return;
        if(settings_.pauseDuringQso&&!c.selectedCall.empty())return;if(contains(settings_.heartbeatBlock,a.from))return;
        reply=a.from+" HEARTBEAT SNR "+snr(a.snr);const auto stored=store_->nextFor(a.from,toGroup ? a.to : "",now);
        if(stored)reply+=" MSG ID "+std::to_string(stored->id);reason="Heartbeat ACK";priority=messagePriorityLow+1;
    } else if(a.command==" QUERY MSGS"&&settings_.autoReply&&settings_.storeForward) {
        const auto stored=store_->nextFor(origin,toGroup ? a.to : "",now);if(stored)reply=replyTo+" YES MSG ID "+std::to_string(stored->id);else if(!all)reply=replyTo+" NO";
    } else if(a.command==" QUERY"&&!all&&settings_.storeForward&&body.starts_with("MSG ")) {
        // Upstream consumes only the ID token; relay/VIA markers follow it.
        std::istringstream tokens(body.substr(4));std::string token;tokens>>token;
        std::int64_t id=0;try { std::size_t used=0;id=std::stoll(token,&used);if(used!=token.size())return; }catch(...){return;}
        const auto item=store_->message(id);if(!item||trim(item->text).empty())return;
        if(!item->to.starts_with('@')&&item->to!=origin&&item->to!=baseCall(origin))return;
        reply=replyTo+" MSG "+trim(item->text)+" FROM "+item->from;reason="Stored message";delivery=id;recipient=origin;
    } else if(a.command==" QUERY CALL"&&settings_.autoReply) {
        const auto calls=parseCallsigns(body);if(calls.empty())return;const auto& who=calls.front();
        for(const auto& [call,item]:heard_)if((call==who||baseCall(call)==who)&&(!settings_.callsignAgingMinutes||now-item.lastUtcMs<settings_.callsignAgingMinutes*60000LL)) {const auto report=snr(item.snr);reply=replyTo+" YES "+(report.empty()?"":report+" ")+"("+ageText(now,item.lastUtcMs)+")";break;}
    }
    if(reply.empty()||(!settings_.autoReply&&all))return;
    if(!receiving_.empty()||(reason!="Heartbeat ACK"&&!c.station.draft.empty()))return;
    if(all)rememberAllcall(a.from,now,reason=="Heartbeat ACK"?5:25);
    const int offset=reason=="Heartbeat ACK" ? heartbeatOffset(c,now,true) : -1;if(offset==-2)return;
    queue(reply,reason,c,now,priority,delivery,recipient,false,offset);
}
std::optional<PendingMessage> MessagingService::next(const MessagingContext& c,std::int64_t now) {
    std::lock_guard lock(mutex_);updateContext(c,now);if(!lastUser_)lastUser_=now;
    if(settings_.watchdogMinutes&&now-lastUser_>=settings_.watchdogMinutes*60000LL)watchdog_=true;
    std::erase_if(pending_,[&](const auto& p){return p.expiresMs<=now||(!p.approved&&p.approvalDeadlineMs<=now)||p.dialHz!=c.station.requestedDialHz||p.stationCall!=c.station.settings.callsign;});std::erase_if(receiving_,[&](const auto& p){return p.second<=now;});std::erase_if(directedReceiving_,[&](const auto& p){return p.second<=now;});
    const bool qsoPause=settings_.pauseDuringQso&&!c.selectedCall.empty();
    const bool baseReady=c.armed&&c.radioReady&&!c.busy&&!c.replay&&!watchdog_&&c.station.draft.empty()&&receiving_.empty()&&inFlight_.empty()&&validCallsign(c.station.settings.callsign)&&!c.station.settings.grid.empty();
    if(!c.replay&&!watchdog_&&!qsoPause&&settings_.heartbeats&&mode(c.station.speed).heartbeat&&settings_.heartbeatMinutes>0&&nextHeartbeat_&&now>=nextHeartbeat_) {
        const int offset=heartbeatOffset(c,now);if(offset!=-2)queue(c.station.settings.callsign+": "+expand(settings_.heartbeatText.empty() ? "HEARTBEAT <MYGRID4>" : settings_.heartbeatText,c,now),"Heartbeat",c,now,messagePriorityLow+1,0,{},false,offset);
        nextHeartbeat_=schedule(now,settings_.heartbeatMinutes,c.station.speed);
    }
    if(!c.replay&&!watchdog_&&!qsoPause&&settings_.cqEnabled&&settings_.cqMinutes>0&&nextCq_&&now>=nextCq_) { queue(expand(cqMessageTemplate(settings_.cqText),c,now),"CQ",c,now,messagePriorityLow);nextCq_=schedule(now,settings_.cqMinutes,c.station.speed); }
    if(!baseReady)return {};
    std::stable_sort(pending_.begin(),pending_.end(),higherPriority);
    for(auto i=pending_.begin();i!=pending_.end();++i) {
        if(!i->approved||i->dueMs>now||(i->requiresAuto&&!settings_.autoReply)||(i->offsetHz>=0?i->offsetHz:c.station.offsetHz)<=0)continue;
        if((i->reason=="Weather WX"||i->reason=="Weather WIND")&&!weatherReady(c,now,i->recipient))continue;
        if(i->priority<=messagePriorityLow&&lastTxMs_&&now-lastTxMs_<=30000)continue;
        if((i->reason=="Heartbeat"||i->reason=="Heartbeat ACK")&&(!mode(c.station.speed).heartbeat||(!i->manual&&qsoPause)))continue;
        auto p=*i;pending_.erase(i);inFlight_[p.id]=p;return p;
    }return {};
}
void MessagingService::heartbeatNow(const MessagingContext& c,std::int64_t now) { std::lock_guard lock(mutex_);if(!mode(c.station.speed).heartbeat)throw std::runtime_error("Heartbeat is unavailable in Turbo mode.");const auto offset=heartbeatOffset(c,now);if(offset==-2)throw std::runtime_error("Heartbeat band is busy.");queue(c.station.settings.callsign+": "+expand(settings_.heartbeatText.empty()?"HEARTBEAT <MYGRID4>":settings_.heartbeatText,c,now),"Heartbeat",c,now,messagePriorityLow+1,0,{},true,offset); }
void MessagingService::messageNow(const std::string& text,const MessagingContext& c,std::int64_t now) { std::lock_guard lock(mutex_);queue(text,"External message",c,now,messagePriorityNormal,0,{},true);if(!pending_.empty()&&pending_.back().text==wireText(upper(text)))pending_.back().requiresAuto=true; }
std::optional<PendingMessage> MessagingService::prepare(const MessagingContext& c,std::int64_t now) {
    std::lock_guard lock(mutex_);if(c.busy||c.replay||watchdog_||!c.station.draft.empty()||!receiving_.empty()||!inFlight_.empty())return {};
    std::stable_sort(pending_.begin(),pending_.end(),higherPriority);
    for(auto i=pending_.begin();i!=pending_.end();++i)if(i->reason!="Weather WX"&&i->reason!="Weather WIND"&&(i->offsetHz>=0?i->offsetHz:c.station.offsetHz)>0&&(i->priority>messagePriorityLow||!lastTxMs_||now-lastTxMs_>30000)&&i->approved&&i->dueMs<=now&&i->expiresMs>now&&i->dialHz==c.station.requestedDialHz&&i->stationCall==c.station.settings.callsign) {auto p=*i;pending_.erase(i);inFlight_[p.id]=p;if((!c.armed||!c.radioReady)&&(settings_.autoReply||p.reason=="Heartbeat"||p.reason=="Heartbeat ACK"||p.reason=="CQ"||p.priority>=messagePriorityHigh))resetTimers(c.station.speed,now);return p;}return {};
}
void MessagingService::abandon(std::uint64_t id) {std::lock_guard lock(mutex_);inFlight_.erase(id);}
std::vector<Activity> MessagingService::heard() const { std::lock_guard lock(mutex_);std::vector<Activity> out;for(const auto& [call,a]:heard_)out.push_back(a);return out; }
void MessagingService::finished(std::uint64_t id,const std::string& text,const MessagingContext& c,std::int64_t now,bool completed,bool started,const std::string& transmittedText) {
    std::lock_guard lock(mutex_);auto found=inFlight_.find(id);
    std::optional<PendingMessage> request;if(found!=inFlight_.end()){request=found->second;inFlight_.erase(found);}
    // Upstream remembers the decoded frames actually started, including a halted prefix.
    if(started&&!transmittedText.empty()){lastTx_=wireText(transmittedText);lastTxMs_=now;}
    else if(completed){lastTx_=wireText(text);lastTxMs_=now;}
    if(completed&&request&&request->deliveryId)store_->delivered(request->deliveryId,request->recipient);
    const auto sent=!transmittedText.empty()?wireText(transmittedText):completed?wireText(text):std::string{};
    if(settings_.writeLogs&&started&&!sent.empty())store_->logTransmit(sent,now,c.station.requestedDialHz,completed);
}
void MessagingService::cancel(bool disableModes,std::int64_t now,Speed speed) {
    std::lock_guard lock(mutex_);cancelWeather();pending_.clear();inFlight_.clear();receiving_.clear();directedReceiving_.clear();
    if(disableModes){nextHeartbeat_=nextCq_=0;settings_.autoReply=false;settings_.heartbeats=false;settings_.cqEnabled=false;heartbeatPaused_=false;}
    else resetTimers(speed,now);
    message_="Pending transmissions cancelled.";
}
void MessagingService::defer(std::uint64_t id,std::int64_t now) { std::lock_guard lock(mutex_);const auto found=inFlight_.find(id);if(found!=inFlight_.end()){auto p=found->second;p.dueMs=now+1000;pending_.push_back(p);inFlight_.erase(found);} }
bool MessagingService::approve(std::uint64_t id,bool yes,std::int64_t now,bool remote,bool confirmationOnly) {
    std::lock_guard lock(mutex_);for(auto i=pending_.begin();i!=pending_.end();++i)if(i->id==id){
        if(i->approved){if(remote||yes||confirmationOnly)return false;pending_.erase(i);return true;}
        if(i->expiresMs<=now||i->approvalDeadlineMs<=now){pending_.erase(i);return false;}
        const auto request=*i;
        if(!publishedApprovals_.contains(id))approvalEvents_.push_back({ApprovalResolution::Request,request,false,now});
        approvalEvents_.push_back({remote?ApprovalResolution::Confirmed:yes?ApprovalResolution::Accepted:ApprovalResolution::Expired,request,yes,now});publishedApprovals_.erase(id);
        if(!yes)pending_.erase(i);else{i->approved=true;i->approvalDeadlineMs=0;i->expiresMs=i->weatherGeneration?std::min(i->expiresMs,now+120000):now+120000;i->queuedMs=now+driftMs_;}return true;
    }return false;
}
std::vector<ApprovalEvent> MessagingService::pollApprovals(std::int64_t now) {
    std::lock_guard lock(mutex_);
    for(auto it=publishedApprovals_.begin();it!=publishedApprovals_.end();){
        const auto found=std::find_if(pending_.begin(),pending_.end(),[&](const auto& p){return p.id==it->first;});
        if(found==pending_.end()||found->approved||found->approvalDeadlineMs<=now||found->expiresMs<=now){
            approvalEvents_.push_back({found!=pending_.end()&&found->approved?ApprovalResolution::Accepted:ApprovalResolution::Expired,it->second,found!=pending_.end()&&found->approved,now});it=publishedApprovals_.erase(it);
        }else ++it;
    }
    for(const auto& p:pending_)if(!p.approved&&p.approvalDeadlineMs>now&&p.expiresMs>now&&!publishedApprovals_.contains(p.id)){publishedApprovals_[p.id]=p;approvalEvents_.push_back({ApprovalResolution::Request,p,false,now});}
    auto events=std::move(approvalEvents_);approvalEvents_.clear();return events;
}
MessagingStatus MessagingService::status() const { std::lock_guard lock(mutex_);return {settings_,pending_,nextHeartbeat_,nextCq_,store_->unreadCount(),watchdog_,message_,heartbeatPaused_}; }
std::string MessagingService::expand(const std::string& source,const MessagingContext& c,std::int64_t now,bool prune) const {
    std::lock_guard lock(mutex_);std::map<std::string,std::string> values{{"<MYCALL>",c.station.settings.callsign},{"<MYGRID4>",c.station.settings.grid.substr(0,4)},{"<MYGRID12>",c.station.settings.grid.substr(0,12)},
        {"<MYINFO>",c.station.settings.info},{"<MYSTATUS>",c.station.settings.status},{"<MYHB>",settings_.heartbeatText},{"<MYCQ>",trim(settings_.cqText).empty()?std::string{}:cqMessageTemplate(settings_.cqText)},{"<MYREPLY>",settings_.replyText},
        {"<MYVERSION>","JS8CALL PRO " JS8PRO_VERSION},{"<MYIDLE>",now-lastUser_<60000?"0M":ageText(now,lastUser_)}};
    if(const auto found=heard_.find(c.selectedCall);found!=heard_.end()){values["<CALL>"]=c.selectedCall;if(found->second.snr> -31)values["<SNR>"]=snr(found->second.snr);values["<TDELTA>"]=std::to_string(static_cast<int>(found->second.driftSeconds*1000))+" MS";}
    std::string out=source;for(int pass=0;pass<4;++pass) { const auto before=out;for(const auto& [key,value]:values){std::size_t pos=0;while((pos=out.find(key,pos))!=std::string::npos){const auto v=upper(value);out.replace(pos,key.size(),v);pos+=v.size();}}if(out==before)break; }
    return prune?std::regex_replace(out,std::regex("<[^>]*>"),""):out;
}
}
