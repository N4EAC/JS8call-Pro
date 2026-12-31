// SPDX-License-Identifier: GPL-3.0-or-later
#include "tci/TciWriteQueue.h"
#include <cstdlib>
#include <iostream>
using namespace js8pro;
void require(bool ok,const char* message) { if(!ok){std::cerr<<message<<'\n';std::exit(1);} }
std::shared_ptr<TciWrite> message(bool audio,std::uint64_t epoch,std::uint8_t value) {
    auto result=std::make_shared<TciWrite>();result->binary=audio;result->epoch=epoch;result->data={value};return result;
}
int main() {
    TciWriteQueue queue;
    auto active=message(true,1,11),cancelled=message(true,1,12),restarted=message(true,3,13);
    require(queue.push(active)&&queue.begin()==active,"First audio write did not start");
    const auto* buffer=active->data.data();
    require(!queue.begin(),"Concurrent WebSocket writes were allowed");
    require(queue.push(cancelled)&&queue.push(restarted),"Audio enqueue failed");
    auto off=message(false,0,21),nextControl=message(false,0,22);
    require(queue.push(off)&&queue.push(nextControl),"Control enqueue failed");
    queue.discardAudioBefore(2);
    require(queue.size()==4&&active->data.data()==buffer&&buffer[0]==11,"Cancellation invalidated the active Beast buffer or retained stale audio");
    queue.complete();
    require(queue.begin()==off,"PTT OFF waited behind unsent audio");queue.complete();
    require(queue.begin()==nextControl,"Control command FIFO order changed");queue.complete();
    require(queue.begin()==restarted,"Cancellation of the old epoch deleted restarted audio");queue.complete();
    require(!queue.begin()&&queue.size()==0,"Completed/cancelled audio was replayed");

    // A full audio queue must still admit OFF and other cleanup commands.
    for(std::size_t i=0;i<TciWriteQueue::audioLimit;++i)require(queue.push(message(true,4,1)),"Audio bound rejected too early");
    require(!queue.push(message(true,4,1)),"Audio queue is unbounded");
    require(queue.push(off)&&queue.begin()==off,"Full audio queue blocked PTT OFF");
    for(std::size_t i=1;i<TciWriteQueue::controlReserve;++i)require(queue.push(message(false,0,2)),"Control reserve rejected too early");
    require(!queue.push(message(false,0,2)),"Control reserve is unbounded");
    queue.discardAudioBefore(5);
    require(queue.size()==TciWriteQueue::controlReserve,"Cancellation removed control commands");
    queue.complete();
    std::cout<<"TCI queue: stable in-flight buffer, one writer, control priority/reserve, epoch cancellation and bounded backlog: PASS\n";
}
