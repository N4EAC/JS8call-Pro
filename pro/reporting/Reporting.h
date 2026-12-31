// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine/MessageEngine.h"
#include "messaging/Store.h"
#include <memory>
#include <vector>
namespace js8pro {
struct ReportingSettings {
    bool enabled=false,psk=true,js8=true,aprs=false,pskTcp=false;
    std::string pskHost="report.pskreporter.info",js8Host="spot.js8call.com",aprsHost="rotate.aprs2.net";
    int pskPort=4739,js8Port=50000,aprsPort=14580;
    std::vector<std::string> block;
    bool n1mm=false,n3fjp=false;
    std::string n1mmHost="127.0.0.1",n3fjpHost="127.0.0.1";
    int n1mmPort=2333,n3fjpPort=1100;
    bool operator==(const ReportingSettings&) const=default;
};
class ReportingService {
public:
    ReportingService();~ReportingService();
    void configure(const ReportingSettings&,const StationSettings&);
    void receive(const Activity&);
    void dialChanged(std::int64_t,Speed);
    std::vector<Activity> pollSpots();
    void flush();
    void logged(const QsoEntry&);
    std::string status() const;
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
struct GridVector {std::string distance,bearing;};
GridVector gridVector(const std::string& origin,const std::string& remote,bool miles=false);
}
