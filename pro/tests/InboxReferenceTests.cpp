// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Store.h"
#include "Inbox.h"
#include <QDateTime>
#include <filesystem>
#include <chrono>
#include <iostream>
#include <cstdlib>
int main(){
    const auto directory=std::filesystem::temp_directory_path()/("js8pro-inbox-parity-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        js8pro::MessageStore pro(directory.string());js8pro::InboxItem item;item.from="K1ABC";item.to="N0CALL";item.text="ORIGINAL SCHEMA";item.utcMs=1700000000000LL;item.dialHz=14078000;const auto id=pro.put(item);
        Inbox upstream(QString::fromStdString((directory/"inbox.db3").string()));if(!upstream.open())return 1;
        const auto read=upstream.value(id);if(read.type()!="UNREAD"||read.params().value("TEXT").toString()!="ORIGINAL SCHEMA"||read.params().value("FROM").toString()!="K1ABC")return 2;
        const auto other=upstream.append(Message("STORE","",{{"FROM","W9XYZ"},{"TO","K1ABC"},{"TEXT","FROM UPSTREAM"},{"UTC","2023-11-14 22:13:20"}}));
        const auto value=pro.message(other);if(!value||value->type!="STORE"||value->text!="FROM UPSTREAM"||value->utcMs!=1700000000000LL)return 3;
        // MainWindow::getNextMessageIdForCallsign scans exact calls first and
        // base calls second using the unchanged upstream Inbox implementation.
        item.type="STORE";item.to="W9XYZ";item.text="BASE FIRST";const auto base=pro.put(item);
        item.to="W9XYZ/P";item.text=" \t\r\n ";pro.put(item);item.text="PORTABLE";const auto exact=pro.put(item);
        const auto originalNext=[&](){
            for(const auto& recipient:{QString("W9XYZ/P"),QString("W9XYZ")})
                for(const auto& pair:upstream.values("STORE","$.params.TO",recipient,0,10))
                    if(!pair.second.params().value("TEXT").toString().trimmed().isEmpty())return std::int64_t(pair.first);
            return std::int64_t(-1);
        };
        auto selected=pro.nextFor("W9XYZ/P","",item.utcMs);if(!selected||selected->id!=exact||selected->id!=originalNext())return 4;
        pro.delivered(exact,"W9XYZ/P");selected=pro.nextFor("W9XYZ/P","",item.utcMs);if(!selected||selected->id!=base||selected->id!=originalNext())return 5;
        item.to="@TEAM";item.utcMs=QDateTime::currentMSecsSinceEpoch();item.text=" \t\r\n ";pro.put(item);
        item.text="GROUP PAYLOAD";item.utcMs-=3600000;const auto group=pro.put(item);
        selected=pro.nextFor("K3ABC","@TEAM",QDateTime::currentMSecsSinceEpoch());
        if(!selected||selected->id!=group||selected->id!=upstream.getNextGroupMessageIdForCallsign("@TEAM","K3ABC"))return 6;
        pro.delivered(group,"K3ABC");if(pro.nextFor("K3ABC","@TEAM",QDateTime::currentMSecsSinceEpoch())||upstream.getNextGroupMessageIdForCallsign("@TEAM","K3ABC")!=-1)return 7;
    }
    std::filesystem::remove_all(directory);std::cout<<"Original JS8Call Inbox read/write interoperability: PASS\n";
}
