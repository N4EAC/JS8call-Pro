// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "messaging/Store.h"
#include "messaging/WeatherQuery.h"
#include <mutex>
#include <random>
#include <map>
#include <deque>
#include <set>
namespace js8pro {
struct MessagingSettings {
    bool weatherReplies=false;
    bool autoReply=false,heartbeats=false,heartbeatAcks=false,cqEnabled=false;
    bool heartbeatNetworking=false,autoReplyOnStartup=false;
    bool relay=true,storeForward=true,confirmation=false,pauseDuringQso=true,heartbeatAnywhere=false,avoidAllcall=false,writeLogs=true;
    int heartbeatMinutes=0,cqMinutes=0,watchdogMinutes=15,callsignAgingMinutes=60,activityAgingMinutes=2;
    std::string heartbeatText,cqText="CQ CQ CQ <MYGRID4>",replyText="HW CPY?";
    std::vector<std::string> groups,allow,block,heartbeatBlock;
};
bool validGroupAddress(const std::string&);
std::string cqMessageTemplate(const std::string&);
void setGroupSubscription(MessagingSettings&,const std::string&,bool enabled);
std::vector<std::string> subscribedGroups(const MessagingSettings&);
struct MessagingContext {
    StationState station;
    std::string selectedCall;
    bool armed=false,monitoring=false,busy=false,replay=false,radioReady=false;
    std::string eot="♢";
};
// Match MainWindow's PriorityLow / PriorityNormal / PriorityHigh.
inline constexpr int messagePriorityLow=10,messagePriorityNormal=100,messagePriorityHigh=1000;
struct PendingMessage {
    std::uint64_t id=0;
    std::string text,reason,recipient;
    int priority=messagePriorityNormal,offsetHz=-1;
    std::int64_t dueMs=0,expiresMs=0,approvalDeadlineMs=0,deliveryId=0,dialHz=0,queuedMs=0;
    std::string stationCall;
    bool approved=true,requiresAuto=true,manual=false;
    std::uint64_t weatherGeneration=0;
};
enum class ApprovalResolution {Request,Accepted,Expired,Confirmed};
struct ApprovalEvent {ApprovalResolution resolution=ApprovalResolution::Request;PendingMessage request;bool accepted=false;std::int64_t utcMs=0;};
struct MessagingStatus {
    MessagingSettings settings;
    std::vector<PendingMessage> pending;
    std::int64_t nextHeartbeatMs=0,nextCqMs=0;
    int unread=0;
    bool watchdog=false;
    std::string message;
    bool heartbeatPaused=false;
};
class MessagingService {
public:
    explicit MessagingService(unsigned seed=std::random_device{}());
    void open(const std::string& directory);
    std::shared_ptr<MessageStore> store() const;
    void configure(const MessagingSettings&,std::int64_t nowMs,Speed speed=Speed::Normal,bool cancelPausedHeartbeat=false);
    void resetTimers(Speed,std::int64_t nowMs,bool heartbeat=true);
    void updateContext(const MessagingContext&,std::int64_t nowMs);
    void framesPrepared(Speed,std::int64_t nowMs);
    void markDirectedOffset(int offset,std::int64_t nowMs);
    void changeDial(std::int64_t oldDial,std::int64_t newDial);
    void clearHeard(const std::string& call={},bool allBands=false);
    MessagingSettings settings() const;
    void touch(std::int64_t nowMs);
    void receiveFrame(const JS8::Event::Decoded&,const MessagingContext&,std::int64_t nowMs,bool replay=false);
    void receiveDirectedLog(const Activity&,const MessagingContext&,std::int64_t nowMs);
    std::optional<WeatherReplyRequest> takeWeatherRequest(const MessagingContext&,std::int64_t nowMs);
    bool weatherTransmissionValid(std::uint64_t id,const MessagingContext&,std::int64_t nowMs,bool started=false) const;
    bool completeWeatherRequest(const WeatherReplyRequest&,const std::string& bulletin,const MessagingContext&,std::int64_t nowMs);
    void receive(const Activity&,const MessagingContext&,std::int64_t nowMs);
    std::optional<PendingMessage> next(const MessagingContext&,std::int64_t nowMs);
    std::optional<PendingMessage> prepare(const MessagingContext&,std::int64_t nowMs);
    void abandon(std::uint64_t);
    void finished(std::uint64_t id,const std::string& text,const MessagingContext&,std::int64_t nowMs,bool completed,bool started,const std::string& transmittedText={});
    void cancel(bool disableModes=true,std::int64_t nowMs=0,Speed speed=Speed::Normal);
    void defer(std::uint64_t id,std::int64_t nowMs);
    bool approve(std::uint64_t,bool,std::int64_t,bool remote=false,bool confirmationOnly=false);
    std::vector<ApprovalEvent> pollApprovals(std::int64_t nowMs);
    void heartbeatNow(const MessagingContext&,std::int64_t nowMs);
    void messageNow(const std::string&,const MessagingContext&,std::int64_t nowMs);
    std::vector<Activity> heard() const;
    MessagingStatus status() const;
    std::string expand(const std::string&,const MessagingContext&,std::int64_t nowMs,bool prune=true) const;
private:
    bool weatherReady(const MessagingContext&,std::int64_t,const std::string& sender={}) const;
    void cancelWeather();
    bool recentlyRepliedAllcall(const std::string&,std::int64_t);
    void rememberAllcall(const std::string&,std::int64_t,int cost);
    std::int64_t schedule(std::int64_t nowMs,int minutes,Speed);
    bool offsetFree(int,const MessagingContext&,std::int64_t) const;
    int heartbeatOffset(const MessagingContext&,std::int64_t nowMs,bool acknowledgment=false);
    void queue(std::string text,std::string reason,const MessagingContext&,std::int64_t nowMs,int priority=messagePriorityNormal,std::int64_t delivery=0,std::string recipient={},bool manual=false,int offset=-1);
    void command(const Activity&,const MessagingContext&,std::int64_t nowMs,const std::string& route={},int depth=0);
    mutable std::recursive_mutex mutex_;
    std::shared_ptr<MessageStore> store_;
    MessagingSettings settings_;
    std::vector<PendingMessage> pending_;
    std::map<std::uint64_t,PendingMessage> publishedApprovals_;
    std::vector<ApprovalEvent> approvalEvents_;
    std::map<std::uint64_t,PendingMessage> inFlight_;
    std::map<std::string,Activity> heard_;
    std::map<std::string,std::map<std::string,Activity>> heardBands_;
    struct AllcallReply {std::int64_t when=0;int cost=0;};
    std::map<std::string,AllcallReply> allcallReplied_;
    std::deque<std::string> allcallOrder_;
    int allcallCost_=0;
    std::map<std::string,std::int64_t> seen_;
    std::map<std::uint64_t,std::int64_t> receiving_;
    // HB ACKs require all directed-message buffers to be closed, not only ours.
    std::map<std::uint64_t,std::int64_t> directedReceiving_;
    std::mt19937 random_;
    std::map<std::uint64_t,WeatherReplyRequest> weatherRequests_;
    std::set<std::uint64_t> weatherStarted_;
    std::map<std::string,std::int64_t> weatherSenders_;
    std::uint64_t weatherGeneration_=1;std::int64_t lastWeather_=0;
    std::uint64_t nextId_=1;
    std::int64_t nextHeartbeat_=0,nextCq_=0,lastUser_=0,lastTxMs_=0;
    bool watchdog_=false,heartbeatPaused_=false;
    std::string selectedCall_;
    int driftMs_=0;
    Speed timingSpeed_=Speed::Normal;
    std::map<int,std::int64_t> bandActivity_,directedOffsets_;
    std::deque<int> directedOrder_;
    std::string lastTx_,message_;
};
}
