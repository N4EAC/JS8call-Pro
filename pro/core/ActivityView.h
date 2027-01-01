// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/Appearance.h"
#include "messaging/Messaging.h"
#include <optional>
#include <set>
namespace js8pro {
void migrateActivitySort(UiPreferences&,int storedVersion);
std::int64_t activityTimestamp(const Activity&);
Activity manualStationActivity(const std::string& call);
bool activityFresh(const Activity&,int minutes,std::int64_t now);
std::string activityAge(std::int64_t timestamp,std::int64_t now);
bool bandActivityVisible(const Activity&,int minutes,std::optional<int> selectedOffset,bool showHeartbeats,std::int64_t now);
std::string bandActivityText(const Activity&,const std::string& eot,const std::string& missing);
unsigned activityHighlight(const Activity&,const UiPreferences&,const std::string& stationCall);
struct ActivityInbox {
    std::map<std::string,int> counts;
    std::map<std::string,Activity> recovered;
    std::int64_t nextExpiryMs=0;
    bool has(const std::string& call) const {return counts.contains(call)&&counts.at(call)>0;}
};
ActivityInbox activityInbox(const std::vector<InboxItem>&,const std::string& stationCall,std::int64_t now,const ActivityInbox* previous=nullptr);
bool callActivityVisible(const Activity&,int minutes,const std::string& selectedCall,const ActivityInbox&,std::int64_t now);
std::string activitySignalText(int snr);
std::string activityDriftText(float seconds);
std::string activityUtcTip(const Activity&);
std::string callActivityFlagTip(const Activity&,bool hasMessage,std::int64_t now);
std::string callActivityFlag(const Activity&,bool hasMessage,std::int64_t now);
void sortActivityRows(std::vector<Activity>&,int by,bool reverse,bool calls,const ActivityInbox&,const std::string& myGrid);
}
