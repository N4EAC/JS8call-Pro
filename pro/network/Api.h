// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/RadioEngine.h"
#include <map>
namespace js8pro {
bool apiBoolean(const std::string&);
struct ApiSettings {
    bool tcp=false,udp=false,acceptTcp=false,acceptUdp=false;
    std::string tcpHost="127.0.0.1",udpHost="127.0.0.1";
    int tcpPort=2442,udpPort=2242,maxClients=10;
    bool operator==(const ApiSettings&) const =default;
};
struct ApiRequest {
    std::int64_t id=0;std::uint64_t client=0;
    std::string type,value;
    std::map<std::string,std::string> params;
    std::map<std::string,std::vector<std::string>> lists{};
    std::string field(const std::string& name) const {const auto p=params.find(name);return p==params.end()?"":p->second;}
};
struct ApiState {
    StationState station;std::string selected,rxText;
    std::vector<Activity> calls,band;
    std::shared_ptr<MessageStore> store;
    bool tuning=false,armed=false,spot=false;
    std::string commandError;
    MessagingStatus messaging;
    bool monitoring=false,ptt=false,multiDecoder=false,enhancedRx=false;
    std::string transmittingText;
    int filterCenterHz=1500,queueDepth=0;
    std::int64_t nowMs=0;

};
class ApiService {
public:
    ApiService();~ApiService();
    void configure(const ApiSettings&);
    std::vector<ApiRequest> poll();
    std::string status() const;
    void respond(const ApiRequest&,const ApiState&);
    void error(const ApiRequest&,const std::string&);
    void activity(const Activity&,const std::string& eot="♢");
    void spot(const Activity&);
    void rig(std::int64_t dial,int offset,bool ptt,std::int64_t utc,bool publishPtt=true);
    void ptt(const PttEvent&);
    void lifecycle(const TransmitLifecycleEvent&);
    void confirmation(const ApprovalEvent&);
    void transmit(const TransmitEvent&);
    void station(const ApiState&);
    void logged(const QsoEntry&,const std::string& adif);
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
