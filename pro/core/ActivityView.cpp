// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/ActivityView.h"
#include "core/upstream/Geodesic.hpp"
#include <QString>
#include <QDateTime>
#include <limits>
#include <QRegularExpression>
#include <algorithm>
#include <sstream>
namespace js8pro {
void migrateActivitySort(UiPreferences& prefs,int version){if(version>=2)return;if(prefs.bandSort>=1&&prefs.bandSort<=3)prefs.bandReverse=!prefs.bandReverse;if(prefs.callSort>=1&&prefs.callSort<=3)prefs.callReverse=!prefs.callReverse;}
std::int64_t activityTimestamp(const Activity& a){return a.lastUtcMs?a.lastUtcMs:a.utcMs;}
Activity manualStationActivity(const std::string& call){Activity a;a.from=call;return a;}
bool activityFresh(const Activity& a,int minutes,std::int64_t now){return !minutes||!activityTimestamp(a)||(now-activityTimestamp(a))/1000/60<minutes;}
std::string activityAge(std::int64_t stamp,std::int64_t now){if(!stamp)return "now";const auto delta=(now-stamp)/1000;if(delta>=86400)return std::to_string(delta/86400)+"d";if(delta>=3600)return std::to_string(delta/3600)+"h";if(delta>=60)return std::to_string(delta/60)+"m";if(delta>=15)return std::to_string(delta-delta%15)+"s";return "now";}
bool bandActivityVisible(const Activity& a,int minutes,std::optional<int> selected,bool heartbeats,std::int64_t now){
    if(a.text.empty())return false;
    if((!selected||a.offsetHz!=*selected)&&!activityFresh(a,minutes,now))return false;
    return heartbeats||(a.to!="@HB"&&a.command!=" HEARTBEAT"&&a.command!=" HEARTBEAT SNR"&&a.text.find(" @HB ")==std::string::npos&&a.text.find(" HEARTBEAT ")==std::string::npos);
}
std::string bandActivityText(const Activity& a,const std::string& eot,const std::string& missing){
    auto text=QString::fromStdString(a.text);while(!text.isEmpty()&&text.back().isSpace())text.chop(1);if(a.lowConfidence)text="["+text+"]";
    if(!a.sequenceValid)text+=' '+QString::fromStdString(missing);else if(a.complete&&a.checksumValid)text+=' '+QString::fromStdString(eot);return text.toStdString();
}
unsigned activityHighlight(const Activity& a,const UiPreferences& prefs,const std::string& mine){
    const auto text=QString::fromStdString(a.text).toUpper();const auto split=text.split(QRegularExpression("[:> ]"),Qt::SkipEmptyParts);std::set<std::string> words;for(const auto& word:split)words.insert(word.toStdString());
    const auto matches=[&](const std::string& config){std::istringstream input(QString::fromStdString(config).toUpper().toStdString());std::string word;while(input>>word)if(words.contains(word))return true;return false;};
    if(matches(prefs.primaryWords))return 3;if(matches(prefs.secondaryWords))return 4;if(words.contains("CQ"))return 1;
    if(!mine.empty()&&text.contains(QString::fromStdString(baseCall(mine)).toUpper())){const auto own=QString::fromStdString(mine).toUpper().toStdString();const auto calls=parseCallsigns(text.toStdString());if(std::find(calls.begin(),calls.end(),own)!=calls.end()||std::find(calls.begin(),calls.end(),baseCall(own))!=calls.end())return 2;}return 0;
}
ActivityInbox activityInbox(const std::vector<InboxItem>& inbox,const std::string& mine,std::int64_t now,const ActivityInbox* previous){
    ActivityInbox state;if(previous)state.recovered=previous->recovered;for(const auto& item:inbox){
        if(item.type=="STORE"&&validGroupAddress(item.to)&&item.utcMs>now-172800000LL){++state.counts[item.to];const auto expiry=item.utcMs+172800000LL;if(!state.nextExpiryMs||expiry<state.nextExpiryMs)state.nextExpiryMs=expiry;}
        if(item.type!="UNREAD"||mine.empty()||(item.to!=mine&&item.to!=baseCall(mine))||!validCallsign(item.from))continue;
        ++state.counts[item.from];auto& a=state.recovered[item.from];if(a.from.empty()||item.utcMs>activityTimestamp(a)){a.from=item.from;a.utcMs=a.lastUtcMs=a.ackUtc=item.utcMs;a.grid=item.grid;a.offsetHz=item.offsetHz;a.snr=item.snr;a.speed=item.speed;a.driftSeconds=item.driftSeconds;a.dialHz=item.dialHz;}
    }return state;
}
bool callActivityVisible(const Activity& a,int minutes,const std::string& selected,const ActivityInbox& inbox,std::int64_t now){return a.from==selected||inbox.has(a.from)||activityFresh(a,minutes,now);}
std::string activitySignalText(int snr){const auto text=formatSignalReport(snr);return text.empty()?text:text+" dB";}
std::string activityDriftText(float seconds){
    const auto ms=1000*seconds;
    if(!std::isfinite(ms)||double(ms)<std::numeric_limits<int>::min()||double(ms)>std::numeric_limits<int>::max())return {};
    return std::to_string(static_cast<int>(ms))+" ms";
}
std::string activityUtcTip(const Activity& a){const auto stamp=activityTimestamp(a);return stamp?QDateTime::fromMSecsSinceEpoch(stamp,Qt::UTC).toString("yyyy-MM-dd HH:mm:ss 'UTC'").toStdString():std::string{};}
std::string callActivityFlagTip(const Activity& a,bool message,std::int64_t now){
    if(message)return "Message Available";
    if(a.ackUtc)return "Hearing Your Station ("+activityAge(a.ackUtc,now)+")";
    if(a.cqUtc&&(now-a.cqUtc)/1000/60<5)return "Calling CQ ("+activityAge(a.cqUtc,now)+")";
    return {};
}
std::string callActivityFlag(const Activity& a,bool message,std::int64_t now){return message?"⚑":a.ackUtc?"★":a.cqUtc&&(now-a.cqUtc)/1000/60<5?"☎":"";}
void sortActivityRows(std::vector<Activity>& rows,int by,bool reverse,bool calls,const ActivityInbox& inbox,const std::string& grid){
    std::stable_sort(rows.begin(),rows.end(),[calls](const auto& a,const auto& b){return calls?a.from<b.from:a.offsetHz<b.offsetHz;});
    if(by)std::stable_sort(rows.begin(),rows.end(),[&](const Activity& a,const Activity& b){
        if(by==1)return activityTimestamp(a)<activityTimestamp(b);
        if(by==2){auto x=a.snr,y=b.snr;if(!reverse){if(x< -60||x>60)x=-x;if(y< -60||y>60)y=-y;}return x<y;}
        if(by==3)return mode(a.speed).periodSeconds>mode(b.speed).periodSeconds;
        if(!calls)return false;if(by==4)return a.offsetHz<b.offsetHz;if(by==7)return a.ackUtc>b.ackUtc;
        const auto origin=QString::fromStdString(grid);const auto x=Geodesic::vector(origin,QString::fromStdString(a.grid)),y=Geodesic::vector(origin,QString::fromStdString(b.grid));
        const auto lhs=by==5?float(x.distance()):float(x.azimuth()),rhs=by==5?float(y.distance()):float(y.azimuth());
        if(!std::isfinite(lhs))return reverse&&std::isfinite(rhs);if(!std::isfinite(rhs))return !reverse;return lhs<rhs;
    });
    if(reverse)std::reverse(rows.begin(),rows.end());if(calls)std::stable_sort(rows.begin(),rows.end(),[&](const auto& a,const auto& b){return inbox.has(a.from)>inbox.has(b.from);});
}
}
