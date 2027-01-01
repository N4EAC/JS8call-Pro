// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/CallMetadata.h"
#include <QDateTime>
#include <QTimeZone>
namespace js8pro {
LoggedCalls loggedCalls(const std::vector<QsoEntry>& entries){
    LoggedCalls result;
    for(auto it=entries.rbegin();it!=entries.rend();++it){
        if(it->call.empty())continue;
        auto& detail=result[it->call];
        if(detail.grid.empty()&&!it->grid.empty())detail.grid=it->grid;
        if(detail.name.empty()&&!it->name.empty())detail.name=it->name;
        if(detail.comments.empty()&&!it->comments.empty())detail.comments=it->comments;
        if(detail.date.empty()&&it->onMs>0)detail.date=QDateTime::fromMSecsSinceEpoch(it->onMs,QTimeZone("UTC")).toString("yyyyMMdd").toStdString();
    }
    return result;
}
CallMetadata callMetadata(const std::string& call,const std::string& liveGrid,const LoggedCalls& history,const std::map<std::string,Contact>& contacts){
    CallMetadata result;result.grid=QString::fromStdString(liveGrid).trimmed().toStdString();
    if(const auto found=history.find(call);found!=history.end()){
        result.worked=true;result.date=found->second.date;result.name=found->second.name;result.comments=found->second.comments;
        if(result.grid.empty())result.grid=QString::fromStdString(found->second.grid).trimmed().toStdString();
    }
    // Explicit Pro contact overrides include intentionally cleared fields.
    if(const auto found=contacts.find(call);found!=contacts.end()){result.name=found->second.name;result.comments=found->second.comments;}
    return result;
}
}
