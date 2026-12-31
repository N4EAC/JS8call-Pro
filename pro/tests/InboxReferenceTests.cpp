// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Store.h"
#include "Inbox.h"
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
    }
    std::filesystem::remove_all(directory);std::cout<<"Original JS8Call Inbox read/write interoperability: PASS\n";
}
