// SPDX-License-Identifier: GPL-3.0-or-later
#include "messaging/Messaging.h"
#include <chrono>
#include <filesystem>
#include <thread>
#include <iostream>
using namespace js8pro;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
int main(int argc,char** argv){const auto directory=std::filesystem::temp_directory_path()/("pro-messaging-soak-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));try{
    const int seconds=argc==3&&std::string(argv[1])=="--soak-seconds"?std::stoi(argv[2]):2;const auto start=std::chrono::steady_clock::now(),deadline=start+std::chrono::seconds(seconds);MessagingService service(19);service.open(directory.string());MessagingSettings prefs;prefs.autoReply=true;prefs.confirmation=true;prefs.watchdogMinutes=0;std::int64_t now=1700000000000LL;service.configure(prefs,now);MessagingContext context;context.station.settings={"N0CALL","EM73","INFO","READY"};context.armed=context.monitoring=context.radioReady=true;std::uint64_t cycles=0,stored=0;
    while(std::chrono::steady_clock::now()<deadline){now+=15000;Activity activity;activity.messageId=++cycles;activity.utcMs=activity.lastUtcMs=now;activity.from="K1ABC";activity.to="N0CALL";activity.command=cycles%40==0?" MSG":" SNR?";activity.payload=activity.command==" MSG"?"SOAK "+std::to_string(cycles):"";activity.text="K1ABC: N0CALL"+activity.command+" "+activity.payload;activity.complete=true;activity.snr=-12;activity.dialHz=context.station.requestedDialHz;service.receive(activity,context,now);service.receive(activity,context,now);
        require(!service.next(context,now),"Unapproved message escaped the approval gate");const auto pending=service.status().pending;require(pending.size()==1,"Duplicate receive produced missing/duplicate automatic replies");service.approve(pending[0].id,true,now);auto blocked=context;blocked.armed=false;require(!service.next(blocked,now),"Disarmed transmitter emitted a reply");const auto reply=service.next(context,now);require(reply.has_value(),"Approved automatic reply disappeared");service.finished(reply->id,reply->text,context,now,true,true);require(service.status().pending.empty(),"Completed reply remained queued");if(activity.command==" MSG")++stored;
        if(cycles%100==0){require(service.store()->unreadCount()==int(stored),"Persistent inbox duplicate suppression failed");auto invalid=activity;invalid.messageId+=100000000;invalid.command=" MSG";invalid.payload="BAD CRC";invalid.checksumValid=false;service.receive(invalid,context,now+1);require(service.store()->unreadCount()==int(stored),"Invalid CRC changed the inbox");std::cout<<"messaging cycles="<<cycles<<" stored="<<stored<<std::endl;}
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    service.cancel();require(service.status().pending.empty(),"Halt left pending automation");{MessageStore reopened(directory.string());require(reopened.unreadCount()==int(stored),"Inbox did not survive reopen");}std::filesystem::remove_all(directory);std::cout<<"SOAK PASS: messaging cycles="<<cycles<<" persisted messages="<<stored<<std::endl;return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"; test data: "<<directory<<'\n';return 1;}}
